// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Writer.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
constexpr double Rate = 598261.0 / 10000;
static void check(HRESULT hr, const char* step)
{
    if (FAILED(hr)) throw std::runtime_error(std::string(step) + " HRESULT=" + std::to_string(uint32_t(hr)));
}
static void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
static std::wstring widen(const std::string& text)
{
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    require(n > 0, "Invalid UTF-8 path");
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, out.data(), n);
    out.resize(n - 1); return out;
}
static ComPtr<IMFSourceReader> reader(const std::string& path)
{
    ComPtr<IMFAttributes> attributes;
    check(MFCreateAttributes(&attributes, 2), "Reader attributes");
    check(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE), "Video processing");
    ComPtr<IMFSourceReader> result;
    check(MFCreateSourceReaderFromURL(widen(path).c_str(), attributes.Get(), &result), "Open recorded MP4");
    return result;
}
static void verify(const std::string& path, int frames, int width, int height, int mode)
{
    auto input = reader(path);
    ComPtr<IMFMediaType> native;
    GUID subtype;
    check(input->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &native), "Native video type");
    check(native->GetGUID(MF_MT_SUBTYPE, &subtype), "Video codec");
    require(subtype == MFVideoFormat_H264, "Video is not H.264");
    UINT32 actualWidth, actualHeight;
    check(MFGetAttributeSize(native.Get(), MF_MT_FRAME_SIZE, &actualWidth, &actualHeight), "Video dimensions");
    require(actualWidth == width && actualHeight == height, "Incorrect MP4 dimensions");
    native.Reset();
    check(input->GetNativeMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &native), "Native audio type");
    check(native->GetGUID(MF_MT_SUBTYPE, &subtype), "Audio codec");
    require(subtype == MFAudioFormat_AAC, "Audio is not AAC");

    check(input->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE), "Disable streams");
    check(input->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE), "Select video");
    ComPtr<IMFMediaType> rgb;
    check(MFCreateMediaType(&rgb), "RGB decoder type");
    check(rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "RGB major type");
    check(rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "RGB subtype");
    check(MFSetAttributeSize(rgb.Get(), MF_MT_FRAME_SIZE, width, height), "Requested decoded dimensions");
    check(input->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, rgb.Get()), "Decode RGB32");
    rgb.Reset();
    check(input->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &rgb), "Decoded video type");
    UINT32 decodedWidth = 0, decodedHeight = 0;
    check(MFGetAttributeSize(rgb.Get(), MF_MT_FRAME_SIZE, &decodedWidth, &decodedHeight), "Decoded dimensions");
    std::cout << "Decoded RGB " << decodedWidth << "x" << decodedHeight << std::endl;
    const LONG stride = static_cast<LONG>(MFGetAttributeUINT32(rgb.Get(), MF_MT_DEFAULT_STRIDE, width * 4));
    int decoded = 0; double videoEnd = 0;
    for (;;)
    {
        DWORD flags = 0; LONGLONG pts = 0; ComPtr<IMFSample> sample;
        check(input->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &pts, &sample), "Read video frame");
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample) continue;
        require(decoded < frames, "Duplicated video frames");
        if (std::abs(pts / 10000000.0 - decoded / Rate) >= 0.003) throw std::runtime_error("Video timestamp at frame " + std::to_string(decoded) + ": got " + std::to_string(pts) + ", expected " + std::to_string(int64_t(decoded / Rate * 10000000)));
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->GetBufferByIndex(0, &buffer), "Decoded pixels");
        BYTE* data = nullptr; DWORD count = 0; LONG rowStride = stride;
        ComPtr<IMF2DBuffer> surface;
        const bool twoD = SUCCEEDED(buffer.As(&surface));
        if (twoD)
        {
            // Decoder surfaces can be wider than the logical frame. Lock2D
            // exposes their actual pitch and logical top row, including when
            // RGB storage is bottom-up; MF_MT_DEFAULT_STRIDE is not that pitch.
            check(surface->Lock2D(&data, &rowStride), "Lock decoded surface");
            require(std::abs(rowStride) >= width * 4, "Invalid decoded surface stride");
        }
        else
        {
            check(buffer->Lock(&data, nullptr, &count), "Lock decoded pixels");
            require(count >= size_t(std::abs(stride)) * height, "Truncated decoded frame");
            if (rowStride < 0) data += size_t(height - 1) * std::abs(rowStride);
        }
        const auto pixel = [&](int x, int y) {
            return data + ptrdiff_t(y) * rowStride + x * 4;
        };
        if (mode == 0)
        {
            unsigned identity = 0;
            for (int bit = 0; bit < 8; ++bit)
            {
                auto p = pixel(16 + bit * 28, 12);
                if ((int(p[0]) + p[1] + p[2]) / 3 > 127) identity |= 1 << bit;
            }
            if (identity != unsigned(decoded % 256)) throw std::runtime_error("Frame identity mismatch: got " + std::to_string(identity) + ", expected " + std::to_string(decoded % 256) + ", decoded size " + std::to_string(decodedWidth) + "x" + std::to_string(decodedHeight) + ", stride " + std::to_string(rowStride) + ", 2D=" + std::to_string(twoD));
        }
        const bool topRed = mode != 2, bottomRed = mode == 1;
        auto top = pixel(width / 2, height / 4), bottom = pixel(width / 2, height * 3 / 4);
        require(top[topRed ? 2 : 0] > 200 && top[topRed ? 0 : 2] < 50, "Top color/orientation incorrect");
        require(bottom[bottomRed ? 2 : 0] > 200 && bottom[bottomRed ? 0 : 2] < 50, "Bottom color/orientation incorrect");
        check(twoD ? surface->Unlock2D() : buffer->Unlock(), "Unlock decoded pixels");
        LONGLONG duration = 0;
        check(sample->GetSampleDuration(&duration), "Video frame duration");
        videoEnd = (pts + duration) / 10000000.0;
        ++decoded;
    }
    require(decoded == frames, "Recorded frame count differs from emulated count");
    require(std::abs(videoEnd - frames / Rate) < 0.004, "Incorrect total video duration");

    input = reader(path);
    check(input->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE), "Disable streams");
    check(input->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE), "Select audio");
    ComPtr<IMFMediaType> pcm;
    check(MFCreateMediaType(&pcm), "PCM decoder type");
    check(pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "PCM major type");
    check(pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM), "PCM subtype");
    check(pcm->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2), "PCM channels");
    check(pcm->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000), "PCM rate");
    check(pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "PCM depth");
    check(input->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, pcm.Get()), "Decode stereo audio");
    size_t audioFrames = 0, measured = 0;
    double energy[2] = {}, audioEnd = 0;
    int crossings[2] = {}, previous[2] = {};
    for (;;)
    {
        DWORD flags = 0; LONGLONG pts = 0; ComPtr<IMFSample> sample;
        check(input->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, &pts, &sample), "Read audio");
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample) continue;
        require(std::abs(pts / 10000000.0 - audioFrames / 48000.0) < 0.05, "Audio timestamps drifted");
        ComPtr<IMFMediaBuffer> buffer; check(sample->ConvertToContiguousBuffer(&buffer), "Decoded PCM");
        BYTE* data = nullptr; DWORD bytes = 0; check(buffer->Lock(&data, nullptr, &bytes), "Lock PCM");
        require(bytes % 4 == 0, "Incorrect stereo PCM alignment");
        auto* samples = reinterpret_cast<const int16_t*>(data);
        for (size_t n = 0; n < bytes / 4; ++n)
        {
            if (audioFrames + n < 4096 || audioFrames + n >= size_t(std::llround(frames / Rate * 48000)) - 2048) continue;
            ++measured;
            for (int c = 0; c < 2; ++c)
            {
                const int v = samples[n * 2 + c]; energy[c] += double(v) * v;
                if (previous[c] < 0 && v >= 0) ++crossings[c]; previous[c] = v;
            }
        }
        check(buffer->Unlock(), "Unlock PCM");
        audioFrames += bytes / 4;
        LONGLONG duration = 0; check(sample->GetSampleDuration(&duration), "Audio duration");
        audioEnd = (pts + duration) / 10000000.0;
    }
    require(measured > 0, "No decoded audio");
    require(std::abs(double(audioFrames) - frames / Rate * 48000) <= 2048, "Audio length does not match video");
    require(std::abs(audioEnd - frames / Rate) < 0.05, "A/V duration mismatch");
    for (int c = 0; c < 2; ++c)
    {
        require(std::sqrt(energy[c] / measured) > 3000, "Silent or damaged audio channel");
        const double frequency = crossings[c] * 48000.0 / measured;
        const double target = mode == 0 && c == 1 ? 880 : 440;
        require(std::abs(frequency - target) < 12, "Wrong audio channel, frequency or playback speed");
    }
    std::cout << "Verified H.264/AAC: " << decoded << " frames, " << audioFrames <<
        " stereo samples, video " << videoEnd << " s, audio " << audioEnd << " s\n";
}

int main(int argc, char** argv)
{
    try
    {
        check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), "COM STA initialization");
        check(MFStartup(MF_VERSION), "Media Foundation initialization");
        const bool generateOnly = argc > 1 && std::string(argv[1]) == "--generate";
        if (generateOnly) { --argc; ++argv; }
        if (argc == 7 && std::string(argv[1]) == "--verify")
        {
            verify(argv[2], std::stoi(argv[3]), std::stoi(argv[4]), std::stoi(argv[5]), std::stoi(argv[6]));
        }
        else
        {
            require(argc == 2 || argc == 5, "Expected output.mp4 [width height frames]");
            const int width = argc == 5 ? std::stoi(argv[2]) : 320;
            const int height = argc == 5 ? std::stoi(argv[3]) : 192;
            const int frames = argc == 5 ? std::stoi(argv[4]) : 180;
            require(width >= 256 && width <= 4096 && height >= 96 && height <= 2304 && frames >= 10 && frames <= 600, "Invalid smoke dimensions");
            Mp4Writer writer;
            require(!writer.open(std::string(argv[1]) + ".odd.mp4", 319, 191), "Odd dimensions must be rejected");
            if (!writer.open(argv[1], width, height)) throw std::runtime_error(writer.lastError());
            bool ok = true;
            // The production GUI opens/closes and emulation thread writes. A
            // dedicated COM worker must handle that same thread transition.
            std::thread emulation([&] {
                int64_t samples = 0;
                for (int frame = 0; frame < frames; ++frame)
                {
                    std::vector<uint8_t> pixels(size_t(width) * height * 4, 0);
                    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x)
                    {
                        auto* p = pixels.data() + (size_t(y) * width + x) * 4;
                        p[y < height / 2 ? 2 : 0] = 255; p[3] = 255;
                    }
                    for (int bit = 0; bit < 8; ++bit) for (int y = 4; y < 24; ++y) for (int x = 8 + bit * 28; x < 28 + bit * 28; ++x)
                    {
                        auto* p = pixels.data() + (size_t(y) * width + x) * 4;
                        p[0] = p[1] = p[2] = frame & (1 << bit) ? 255 : 0;
                    }
                    const int64_t end = std::llround((frame + 1) / Rate * 48000);
                    std::vector<int16_t> audio(size_t(end - samples) * 2);
                    for (int64_t n = samples; n < end; ++n) for (int c = 0; c < 2; ++c)
                        audio[(n - samples) * 2 + c] = std::sin(n * 6.283185307179586 * (c ? 880 : 440) / 48000) * 12000;
                    if (!writer.writeFrame(pixels.data(), width * 4, audio.data(), audio.size() / 2)) { ok = false; break; }
                    samples = end;
                    if (frame % 30 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(70));
                }
            });
            emulation.join();
            if (!ok || !writer.close()) throw std::runtime_error(writer.lastError());
            if (!generateOnly) verify(argv[1], frames, width, height, 0);
            else std::cout << "Generated " << frames << " frames for independent cropped-size decoder verification\n";
        }
        MFShutdown(); CoUninitialize(); return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
