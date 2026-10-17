// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Writer.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreVideo/CoreVideo.h>
#import <VideoToolbox/VideoToolbox.h>

namespace {
constexpr int Rate = 598261;
constexpr int Scale = 10000;
constexpr int SampleRate = 48000;
std::string describe(NSError* error)
{
    return error ? std::string(error.localizedDescription.UTF8String)
                 : "The MP4 encoder did not accept the media data.";
}
}

struct Mp4Writer::Impl
{
    AVAssetWriter* writer = nil;
    AVAssetWriterInput* video = nil;
    AVAssetWriterInput* audio = nil;
    AVAssetWriterInputPixelBufferAdaptor* adaptor = nil;
    CMAudioFormatDescriptionRef pcmFormat = nullptr;
    int width = 0, height = 0;
    int64_t videoFrames = 0, audioFrames = 0;
    ~Impl() { if (pcmFormat) CFRelease(pcmFormat); }

    // Both inputs must be allowed to drain independently. Never drop a frame
    // or use wall-clock timestamps when a codec applies backpressure.
    bool append(CVPixelBufferRef pixels, CMSampleBufferRef pcm, std::string& error)
    {
        bool needVideo = pixels != nullptr, needAudio = pcm != nullptr;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (needVideo || needAudio)
        {
            if (writer.status != AVAssetWriterStatusWriting)
            {
                error = describe(writer.error);
                return false;
            }
            bool progressed = false;
            if (needVideo && video.readyForMoreMediaData)
            {
                if (![adaptor appendPixelBuffer:pixels
                          withPresentationTime:CMTimeMake(videoFrames * Scale, Rate)])
                { error = describe(writer.error); return false; }
                needVideo = false;
                progressed = true;
            }
            if (needAudio && audio.readyForMoreMediaData)
            {
                if (![audio appendSampleBuffer:pcm])
                { error = describe(writer.error); return false; }
                needAudio = false;
                progressed = true;
            }
            if (!progressed)
            {
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    error = "MP4 encoder backpressure timeout at frame " + std::to_string(videoFrames) +
                        " (video pending=" + std::to_string(needVideo) + ", audio pending=" +
                        std::to_string(needAudio) + "). " + describe(writer.error);
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        return true;
    }

    CMSampleBufferRef makeAudio(const int16_t* samples, size_t count)
    {
        if (!count) return nullptr;
        const size_t bytes = count * 4;
        CMBlockBufferRef block = nullptr;
        if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, bytes,
                kCFAllocatorDefault, nullptr, 0, bytes, 0, &block) != noErr) return nullptr;
        if (CMBlockBufferReplaceDataBytes(samples, block, 0, bytes) != noErr)
        { CFRelease(block); return nullptr; }
        CMSampleTimingInfo timing {CMTimeMake(1, SampleRate),
            CMTimeMake(audioFrames, SampleRate), kCMTimeInvalid};
        const size_t sampleSize = 4;
        CMSampleBufferRef buffer = nullptr;
        const OSStatus status = CMSampleBufferCreateReady(kCFAllocatorDefault, block,
            pcmFormat, count, 1, &timing, 1, &sampleSize, &buffer);
        CFRelease(block);
        return status == noErr ? buffer : nullptr;
    }
};

Mp4Writer::Mp4Writer() = default;
Mp4Writer::~Mp4Writer() { close(); }

bool Mp4Writer::open(const std::string& path, int width, int height)
{
    close();
    error.clear();
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        (width & 1) || (height & 1))
    { error = "H.264 requires positive, even video dimensions up to 8192 pixels."; return false; }
    @autoreleasepool {
        @try {
            auto state = std::make_unique<Impl>();
            NSString* name = [NSString stringWithUTF8String:path.c_str()];
            if (!name.length) { error = "Invalid MP4 output filename."; return false; }
            NSURL* url = [NSURL fileURLWithPath:name];
            BOOL directory = NO;
            if ([[NSFileManager defaultManager] fileExistsAtPath:name isDirectory:&directory])
            {
                NSError* removeError = nil;
                if (directory || ![[NSFileManager defaultManager] removeItemAtURL:url error:&removeError])
                { error = "Cannot replace the selected MP4 output file."; return false; }
            }
            NSError* nativeError = nil;
            state->writer = [[AVAssetWriter alloc] initWithURL:url fileType:AVFileTypeMPEG4 error:&nativeError];
            if (!state->writer) { error = describe(nativeError); return false; }
            state->writer.shouldOptimizeForNetworkUse = NO;
            NSDictionary* videoSettings = @{
                AVVideoCodecKey: AVVideoCodecTypeH264,
                AVVideoWidthKey: @(width), AVVideoHeightKey: @(height),
                AVVideoEncoderSpecificationKey: @{
                    (__bridge NSString*)kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder: @YES},
                AVVideoCompressionPropertiesKey: @{
                    AVVideoAverageBitRateKey: @50000000,
                    AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
                    AVVideoAllowFrameReorderingKey: @NO,
                    AVVideoExpectedSourceFrameRateKey: @(double(Rate) / Scale),
                    AVVideoMaxKeyFrameIntervalKey: @120}
            };
            if (![state->writer canApplyOutputSettings:videoSettings forMediaType:AVMediaTypeVideo])
            { error = "H.264 cannot encode this resolution. Reduce the internal render scale."; return false; }
            state->video = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeVideo outputSettings:videoSettings];
            // The emulator pushes live samples. This controls input readiness,
            // not timestamps: we always wait for space and never discard data.
            state->video.expectsMediaDataInRealTime = YES;
            state->video.mediaTimeScale = Rate;
            NSDictionary* attributes = @{
                (__bridge NSString*)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                (__bridge NSString*)kCVPixelBufferWidthKey: @(width),
                (__bridge NSString*)kCVPixelBufferHeightKey: @(height),
                (__bridge NSString*)kCVPixelBufferIOSurfacePropertiesKey: @{}};
            state->adaptor = [[AVAssetWriterInputPixelBufferAdaptor alloc]
                initWithAssetWriterInput:state->video sourcePixelBufferAttributes:attributes];
            AudioStreamBasicDescription asbd {};
            asbd.mSampleRate = SampleRate;
            asbd.mFormatID = kAudioFormatLinearPCM;
            asbd.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
            asbd.mBytesPerPacket = 4; asbd.mFramesPerPacket = 1;
            asbd.mBytesPerFrame = 4; asbd.mChannelsPerFrame = 2; asbd.mBitsPerChannel = 16;
            if (CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &asbd, 0, nullptr,
                    0, nullptr, nullptr, &state->pcmFormat) != noErr)
            { error = "Cannot initialize the MP4 audio format."; return false; }
            NSDictionary* audioSettings = @{AVFormatIDKey: @(kAudioFormatMPEG4AAC),
                AVSampleRateKey: @48000, AVNumberOfChannelsKey: @2, AVEncoderBitRateKey: @256000};
            state->audio = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeAudio
                outputSettings:audioSettings sourceFormatHint:state->pcmFormat];
            state->audio.expectsMediaDataInRealTime = YES;
            if (![state->writer canAddInput:state->video] || ![state->writer canAddInput:state->audio])
            { error = "Cannot add the H.264/AAC tracks to the MP4 file."; return false; }
            [state->writer addInput:state->video];
            [state->writer addInput:state->audio];
            if (![state->writer startWriting]) { error = describe(state->writer.error); return false; }
            [state->writer startSessionAtSourceTime:kCMTimeZero];
            state->width = width; state->height = height;
            impl = std::move(state);
            return true;
        } @catch (NSException* exception) {
            error = exception.reason.UTF8String;
            return false;
        }
    }
}

bool Mp4Writer::writeFrame(const uint8_t* bgra, size_t stride,
                           const int16_t* stereo, size_t audioCount)
{
    if (!impl || !error.empty()) return false;
    if (!bgra || stride < size_t(impl->width) * 4 || !audioCount || audioCount > 96000 || !stereo)
    { error = "Invalid MP4 frame or audio buffer."; return false; }
    @autoreleasepool {
        CVPixelBufferRef pixel = nullptr;
        auto pool = impl->adaptor.pixelBufferPool;
        if (!pool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pixel) != kCVReturnSuccess)
        { error = "Cannot allocate the H.264 pixel buffer."; return false; }
        if (CVPixelBufferLockBaseAddress(pixel, 0) != kCVReturnSuccess)
        { CFRelease(pixel); error = "Cannot access the H.264 pixel buffer."; return false; }
        auto* dst = static_cast<uint8_t*>(CVPixelBufferGetBaseAddress(pixel));
        const size_t dstStride = CVPixelBufferGetBytesPerRow(pixel);
        for (int y = 0; y < impl->height; ++y)
            std::memcpy(dst + y * dstStride, bgra + y * stride, size_t(impl->width) * 4);
        CVPixelBufferUnlockBaseAddress(pixel, 0);
        CMSampleBufferRef audio = impl->makeAudio(stereo, audioCount);
        if (audioCount && !audio)
        { CFRelease(pixel); error = "Cannot allocate the AAC input samples."; return false; }
        const bool ok = impl->append(pixel, audio, error);
        CFRelease(pixel);
        if (audio) CFRelease(audio);
        if (ok) { ++impl->videoFrames; impl->audioFrames += audioCount; }
        return ok;
    }
}

bool Mp4Writer::close()
{
    if (!impl) return error.empty();
    @autoreleasepool {
        if (error.empty() && impl->videoFrames)
        {
            const int64_t expectedSamples = std::llround(double(impl->videoFrames) * Scale * SampleRate / Rate);
            // Fill only the final sub-frame resampler tail. Session end trims
            // AAC padding/priming to the exact video duration in the MP4.
            while (error.empty() && impl->audioFrames < expectedSamples)
            {
                const size_t count = std::min<int64_t>(1024, expectedSamples - impl->audioFrames);
                std::vector<int16_t> silence(count * 2, 0);
                CMSampleBufferRef pcm = impl->makeAudio(silence.data(), count);
                if (!pcm) { error = "Cannot finish the MP4 audio track."; break; }
                const bool ok = impl->append(nullptr, pcm, error);
                CFRelease(pcm);
                if (!ok) break;
                impl->audioFrames += count;
            }
            if (error.empty())
            {
                [impl->writer endSessionAtSourceTime:CMTimeMake(impl->videoFrames * Scale, Rate)];
                [impl->video markAsFinished];
                [impl->audio markAsFinished];
                dispatch_semaphore_t finished = dispatch_semaphore_create(0);
                [impl->writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(finished); }];
                if (dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW, 30LL * NSEC_PER_SEC)))
                    error = "Timed out while finalizing the MP4 file.";
                else if (impl->writer.status != AVAssetWriterStatusCompleted)
                    error = describe(impl->writer.error);
            }
        }
        else if (error.empty()) error = "No emulated video frames were recorded.";
        if (!error.empty()) [impl->writer cancelWriting];
        impl.reset();
    }
    return error.empty();
}
