// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Writer.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <initguid.h>
#include <codecapi.h>
#include <climits>
#include <wrl/client.h>
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace {
constexpr int64_t Rate = 598261, Scale = 10000, AudioRate = 48000;
constexpr int64_t Ticks = 10000000;
// Quotient/remainder arithmetic avoids both accumulated rounding and overflow
// in long recordings. Windows media timestamps use 100-nanosecond units.
int64_t videoTime(int64_t frame)
{
    return frame / Rate * (Scale * Ticks) + frame % Rate * (Scale * Ticks) / Rate;
}
int64_t audioTime(int64_t sample)
{
    return sample / AudioRate * Ticks + sample % AudioRate * Ticks / AudioRate;
}
int64_t videoSamples(int64_t frame)
{
    return frame / Rate * (Scale * AudioRate) +
        (frame % Rate * (Scale * AudioRate) + Rate / 2) / Rate;
}
std::string describe(const char* step, HRESULT hr)
{
    std::ostringstream result;
    result << step << " (Windows error 0x" << std::hex << std::uppercase <<
        std::setw(8) << std::setfill('0') << static_cast<uint32_t>(hr) << ").";
    return result.str();
}
std::wstring widen(const std::string& text)
{
    if (text.empty() || text.size() > INT_MAX) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!size) return {};
    std::wstring result(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
            static_cast<int>(text.size()), result.data(), size)) return {};
    return result;
}
}

struct Mp4Writer::Impl
{
    enum class Job { Open, Frame, Finish };
    std::thread worker;
    std::mutex mutex;
    std::condition_variable workReady, workDone;
    bool pending = false, quitting = false, success = false;
    Job job = Job::Open;
    std::string failure;
    std::wstring path;
    int width, height;
    std::vector<uint8_t> pixels;
    std::vector<int16_t> pcm;

    // The interfaces and COM apartment belong exclusively to worker. Qt's GUI
    // thread opens/closes recordings; the emulation thread supplies each frame.
    // A single bounded handoff gives backpressure without dropping frames or
    // passing apartment-bound interfaces between those threads.
    ComPtr<IMFSinkWriter> sink;
    DWORD videoStream = 0, audioStream = 0;
    int64_t frames = 0, samples = 0;

    Impl(std::wstring name, int w, int h) : path(std::move(name)), width(w), height(h)
    {
        worker = std::thread([this] { run(); });
    }
    ~Impl()
    {
        { std::lock_guard<std::mutex> lock(mutex); quitting = true; }
        workReady.notify_one();
        worker.join();
    }
    bool dispatch(Job next)
    {
        std::unique_lock<std::mutex> lock(mutex);
        job = next; pending = true;
        workReady.notify_one();
        workDone.wait(lock, [this] { return !pending; });
        return success;
    }
    bool check(HRESULT hr, const char* step)
    {
        if (SUCCEEDED(hr)) return true;
        failure = describe(step, hr);
        return false;
    }

    bool configure(bool hardware)
    {
        sink.Reset();
        ComPtr<IMFAttributes> attributes;
        if (!check(MFCreateAttributes(&attributes, 3), "Cannot create MP4 settings") ||
            !check(attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hardware), "Cannot select H.264 encoder") ||
            !check(attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE), "Cannot enable offline MP4 recording") ||
            !check(MFCreateSinkWriterFromURL(path.c_str(), nullptr, attributes.Get(), &sink), "Cannot create MP4 output")) return false;

        ComPtr<IMFMediaType> video;
        if (!check(MFCreateMediaType(&video), "Cannot create H.264 format") ||
            !check(video->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Cannot set video type") ||
            !check(video->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264), "H.264 is unavailable") ||
            !check(video->SetUINT32(MF_MT_AVG_BITRATE, 50000000), "Cannot set 50,000 kb/s bitrate") ||
            !check(video->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Cannot set progressive video") ||
            !check(video->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High), "Cannot select H.264 High profile") ||
            !check(MFSetAttributeSize(video.Get(), MF_MT_FRAME_SIZE, width, height), "Cannot set video dimensions") ||
            !check(MFSetAttributeRatio(video.Get(), MF_MT_FRAME_RATE, Rate, Scale), "Cannot set video rate") ||
            !check(MFSetAttributeRatio(video.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Cannot set square pixels") ||
            !check(sink->AddStream(video.Get(), &videoStream), "Cannot add H.264 track")) return false;

        // High-profile hardware/software encoders may enable B pictures by
        // default. Disable reordering and adaptive frame-rate changes before
        // setting the input format: every emulation frame keeps its own PTS.
        ComPtr<IMFAttributes> encoding;
        if (!check(MFCreateAttributes(&encoding, 4), "Cannot create H.264 encoding parameters") ||
            !check(encoding->SetUINT32(CODECAPI_AVEncMPVDefaultBPictureCount, 0), "Cannot disable H.264 frame reordering") ||
            !check(encoding->SetUINT32(CODECAPI_AVEncAdaptiveMode, eAVEncAdaptiveMode_None), "Cannot disable adaptive frame dropping") ||
            !check(encoding->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_UnconstrainedVBR), "Cannot select bitrate control") ||
            !check(encoding->SetUINT32(CODECAPI_AVEncCommonMeanBitRate, 50000000), "Cannot set encoder target bitrate")) return false;
        ComPtr<IMFMediaType> input;
        if (!check(MFCreateMediaType(&input), "Cannot create RGB input") ||
            !check(input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Cannot set RGB type") ||
            !check(input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "Cannot set BGRA input") ||
            !check(input->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Cannot set RGB scan order") ||
            !check(input->SetUINT32(MF_MT_DEFAULT_STRIDE, width * 4), "Cannot set top-down BGRA stride") ||
            !check(MFSetAttributeSize(input.Get(), MF_MT_FRAME_SIZE, width, height), "Cannot set RGB dimensions") ||
            !check(MFSetAttributeRatio(input.Get(), MF_MT_FRAME_RATE, Rate, Scale), "Cannot set RGB rate") ||
            !check(MFSetAttributeRatio(input.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Cannot set RGB aspect ratio") ||
            !check(sink->SetInputMediaType(videoStream, input.Get(), encoding.Get()), "H.264 cannot encode this render size; try a lower render scale")) return false;

        ComPtr<IMFMediaType> audio;
        // The Windows system AAC encoder supports stereo up to 192 kb/s.
        // Keep the same independent 48 kHz emulation audio as the Mac capture.
        if (!check(MFCreateMediaType(&audio), "Cannot create AAC format") ||
            !check(audio->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "Cannot set AAC type") ||
            !check(audio->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC), "AAC is unavailable") ||
            !check(audio->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2), "Cannot set stereo AAC") ||
            !check(audio->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, AudioRate), "Cannot set AAC rate") ||
            !check(audio->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "Cannot set AAC sample depth") ||
            !check(audio->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000), "Cannot set AAC bitrate") ||
            !check(audio->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0), "Cannot select MP4 AAC payload") ||
            !check(sink->AddStream(audio.Get(), &audioStream), "Cannot add AAC track")) return false;

        ComPtr<IMFMediaType> audioInput;
        if (!check(MFCreateMediaType(&audioInput), "Cannot create PCM format") ||
            !check(audioInput->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "Cannot set PCM type") ||
            !check(audioInput->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM), "Cannot set PCM subtype") ||
            !check(audioInput->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2), "Cannot set stereo PCM") ||
            !check(audioInput->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, AudioRate), "Cannot set PCM rate") ||
            !check(audioInput->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "Cannot set PCM depth") ||
            !check(audioInput->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4), "Cannot set PCM alignment") ||
            !check(audioInput->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, AudioRate * 4), "Cannot set PCM byte rate") ||
            !check(sink->SetInputMediaType(audioStream, audioInput.Get(), nullptr), "Cannot initialize AAC encoder") ||
            !check(sink->BeginWriting(), "Cannot start H.264/AAC recording")) return false;
        return true;
    }

    bool append(DWORD stream, const void* data, DWORD bytes, int64_t time, int64_t duration)
    {
        ComPtr<IMFMediaBuffer> buffer;
        ComPtr<IMFSample> sample;
        if (!check(MFCreateMemoryBuffer(bytes, &buffer), "Cannot allocate MP4 input buffer")) return false;
        BYTE* destination = nullptr;
        if (!check(buffer->Lock(&destination, nullptr, nullptr), "Cannot access MP4 input buffer")) return false;
        std::memcpy(destination, data, bytes);
        const HRESULT unlocked = buffer->Unlock();
        if (!check(unlocked, "Cannot unlock MP4 input buffer") ||
            !check(buffer->SetCurrentLength(bytes), "Cannot set MP4 input length") ||
            !check(MFCreateSample(&sample), "Cannot create MP4 sample") ||
            !check(sample->AddBuffer(buffer.Get()), "Cannot attach MP4 sample") ||
            !check(sample->SetSampleTime(time), "Cannot timestamp MP4 sample") ||
            !check(sample->SetSampleDuration(duration), "Cannot set MP4 sample duration") ||
            !check(sink->WriteSample(stream, sample.Get()), "Cannot encode MP4 sample")) return false;
        return true;
    }
    bool write()
    {
        if (!sink) { failure = "MP4 recording is not open."; return false; }
        const int64_t count = static_cast<int64_t>(pcm.size() / 2);
        if (!append(videoStream, pixels.data(), static_cast<DWORD>(pixels.size()),
                videoTime(frames), videoTime(frames + 1) - videoTime(frames))) return false;
        ++frames;
        if (!append(audioStream, pcm.data(), static_cast<DWORD>(pcm.size() * sizeof(int16_t)),
                audioTime(samples), audioTime(samples + count) - audioTime(samples))) return false;
        samples += count;
        return true;
    }
    bool finish()
    {
        if (!sink) return failure.empty();
        if (!frames && failure.empty()) failure = "No emulated video frames were recorded.";
        if (failure.empty())
        {
            const int64_t missing = std::max<int64_t>(0, videoSamples(frames) - samples);
            if (missing)
            {
                std::vector<int16_t> silence(static_cast<size_t>(missing) * 2, 0);
                if (append(audioStream, silence.data(), static_cast<DWORD>(silence.size() * sizeof(int16_t)),
                        audioTime(samples), audioTime(samples + missing) - audioTime(samples))) samples += missing;
            }
        }
        // Always attempt to finalize already accepted frames on an encoding
        // error, but keep the original error visible to the user.
        const HRESULT hr = sink->Finalize();
        if (failure.empty()) check(hr, "Cannot finalize MP4 file");
        sink.Reset();
        return failure.empty();
    }
    void run()
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const HRESULT mf = SUCCEEDED(com) ? MFStartup(MF_VERSION) : com;
        const bool ready = SUCCEEDED(com) && SUCCEEDED(mf);
        if (!ready) failure = describe("Windows Media Foundation is unavailable; Windows N requires Media Feature Pack", mf);
        for (;;)
        {
            std::unique_lock<std::mutex> lock(mutex);
            workReady.wait(lock, [this] { return pending || quitting; });
            if (quitting) break;
            const Job current = job;
            lock.unlock();
            bool ok = false;
            try
            {
                if (ready)
                {
                    if (current == Job::Open)
                    {
                        ok = configure(true);
                        if (!ok) { failure.clear(); ok = configure(false); }
                    }
                    else if (current == Job::Frame) ok = write();
                    else ok = finish();
                }
            }
            catch (const std::exception& exception) { failure = exception.what(); }
            catch (...) { failure = "Unexpected Windows MP4 encoder error."; }
            lock.lock();
            success = ok; pending = false;
            lock.unlock();
            workDone.notify_one();
        }
        sink.Reset();
        if (SUCCEEDED(mf) && SUCCEEDED(com)) MFShutdown();
        if (SUCCEEDED(com)) CoUninitialize();
    }
};

Mp4Writer::Mp4Writer() = default;
Mp4Writer::~Mp4Writer() { close(); }
bool Mp4Writer::open(const std::string& path, int width, int height)
{
    close(); error.clear();
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || (width & 1) || (height & 1))
    { error = "H.264 requires positive, even video dimensions up to 8192 pixels."; return false; }
    auto name = widen(path);
    if (name.empty() || name.find(L'\0') != std::wstring::npos)
    { error = "Invalid MP4 output filename."; return false; }
    try
    {
        auto state = std::make_unique<Impl>(std::move(name), width, height);
        if (!state->dispatch(Impl::Job::Open)) { error = state->failure; return false; }
        impl = std::move(state);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
bool Mp4Writer::writeFrame(const uint8_t* bgra, size_t stride, const int16_t* stereo, size_t count)
{
    if (!impl || !error.empty()) return false;
    if (!bgra || stride < size_t(impl->width) * 4 || !stereo || !count || count > 96000)
    { error = "Invalid MP4 video or audio buffer."; return false; }
    try
    {
        impl->pixels.resize(size_t(impl->width) * impl->height * 4);
        for (int y = 0; y < impl->height; ++y)
            std::memcpy(impl->pixels.data() + size_t(y) * impl->width * 4,
                bgra + size_t(y) * stride, size_t(impl->width) * 4);
        impl->pcm.assign(stereo, stereo + count * 2);
        if (!impl->dispatch(Impl::Job::Frame)) { error = impl->failure; return false; }
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
bool Mp4Writer::close()
{
    if (!impl) return error.empty();
    if (!error.empty() && impl->failure.empty()) impl->failure = error;
    if (!impl->dispatch(Impl::Job::Finish) && error.empty()) error = impl->failure;
    impl.reset();
    return error.empty();
}
