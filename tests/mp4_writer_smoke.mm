// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Writer.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>

static bool verify(const char* path, int count, int width, int height, int mode)
{
    AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:
        [NSString stringWithUTF8String:path]] options:@{AVURLAssetPreferPreciseDurationAndTimingKey:@YES}];
    AVAssetTrack* video = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
    AVAssetTrack* audio = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
    if (!video || !audio || CMFormatDescriptionGetMediaSubType((__bridge CMFormatDescriptionRef)video.formatDescriptions.firstObject) != kCMVideoCodecType_H264 ||
        CMFormatDescriptionGetMediaSubType((__bridge CMFormatDescriptionRef)audio.formatDescriptions.firstObject) != kAudioFormatMPEG4AAC)
    { std::cerr << "Missing H.264/AAC tracks\n"; return false; }
    const double duration = count * 10000.0 / 598261.0;
    if (std::abs(CMTimeGetSeconds(asset.duration) - duration) > 0.02 ||
        std::abs(CMTimeGetSeconds(audio.timeRange.duration) - duration) > 0.025)
    { std::cerr << "Incorrect audio/video duration\n"; return false; }
    NSError* error = nil;
    AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset:asset error:&error];
    AVAssetReaderTrackOutput* output = [[AVAssetReaderTrackOutput alloc] initWithTrack:video
        outputSettings:@{(__bridge NSString*)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_32BGRA)}];
    [reader addOutput:output];
    if (![reader startReading]) return false;
    int decoded = 0;
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer])
    {
        const double pts = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
        CVPixelBufferRef pixel = CMSampleBufferGetImageBuffer(sample);
        CVPixelBufferLockBaseAddress(pixel, kCVPixelBufferLock_ReadOnly);
        const auto* data = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddress(pixel));
        const size_t stride = CVPixelBufferGetBytesPerRow(pixel);
        bool valid = CVPixelBufferGetWidth(pixel) == size_t(width) && CVPixelBufferGetHeight(pixel) == size_t(height) &&
            std::abs(pts - decoded * 10000.0 / 598261.0) < 0.00001;
        const uint8_t* top = data + 4 * stride + (width / 2) * 4;
        const uint8_t* bottom = data + (height - 5) * stride + (width / 2) * 4;
        const bool topRed = mode != 2, bottomRed = mode == 1;
        valid &= top[topRed ? 2 : 0] > 170 && top[topRed ? 0 : 2] < 80;
        valid &= bottom[bottomRed ? 2 : 0] > 170 && bottom[bottomRed ? 0 : 2] < 80;
        if (mode == 0)
        {
            unsigned number = 0;
            for (int bit = 0; bit < 8; ++bit)
                if (data[24 * stride + (24 + bit * 24) * 4] > 128) number |= 1u << bit;
            valid &= number == (unsigned(decoded) & 255);
        }
        CVPixelBufferUnlockBaseAddress(pixel, kCVPixelBufferLock_ReadOnly);
        CFRelease(sample);
        if (!valid) { std::cerr << "Video order/orientation/timestamp mismatch at " << decoded << "\n"; return false; }
        ++decoded;
    }
    if (decoded != count || reader.status != AVAssetReaderStatusCompleted)
    { std::cerr << "Frame count " << decoded << " != " << count << "\n"; return false; }
    reader = [[AVAssetReader alloc] initWithAsset:asset error:&error];
    output = [[AVAssetReaderTrackOutput alloc] initWithTrack:audio outputSettings:@{
        AVFormatIDKey:@(kAudioFormatLinearPCM), AVSampleRateKey:@48000,
        AVNumberOfChannelsKey:@2, AVLinearPCMBitDepthKey:@16,
        AVLinearPCMIsFloatKey:@NO, AVLinearPCMIsNonInterleaved:@NO}];
    [reader addOutput:output];
    if (![reader startReading]) return false;
    int64_t samples = 0;
    long double energy = 0;
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer])
    {
        CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
        const size_t bytes = CMBlockBufferGetDataLength(block);
        std::vector<int16_t> pcm(bytes / 2);
        if (CMBlockBufferCopyDataBytes(block, 0, bytes, pcm.data()) != noErr) { CFRelease(sample); return false; }
        samples += CMSampleBufferGetNumSamples(sample);
        for (int16_t value : pcm) energy += static_cast<long double>(value) * value;
        CFRelease(sample);
    }
    if (reader.status != AVAssetReaderStatusCompleted || std::abs(samples - duration * 48000) > 1024 ||
        energy / std::max<int64_t>(1, samples * 2) < 250000)
    { std::cerr << "Incorrect or silent AAC audio: " << samples << " samples\n"; return false; }
    std::cout << "OK H.264/AAC: " << decoded << " frames, " << samples << " audio samples, " << duration << " seconds\n";
    return true;
}

int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc == 7 && std::strcmp(argv[1], "--verify") == 0)
            return verify(argv[2], std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5]), std::atoi(argv[6])) ? 0 : 1;
        if (argc != 2) return 2;
        Mp4Writer writer;
        if (writer.open(std::string(argv[1]) + ".invalid", 321, 181)) return 3;
        if (!writer.open(argv[1], 320, 192)) { std::cerr << writer.lastError() << "\n"; return 4; }
        std::vector<uint8_t> pixels(320 * 192 * 4);
        int64_t samples = 0;
        for (int frame = 0; frame < 180; ++frame)
        {
            for (int y = 0; y < 192; ++y) for (int x = 0; x < 320; ++x)
            {
                auto* p = pixels.data() + (y * 320 + x) * 4;
                p[0] = y < 96 ? 0 : 255; p[1] = 0; p[2] = y < 96 ? 255 : 0; p[3] = 255;
                for (int bit = 0; bit < 8; ++bit) if (y >= 16 && y < 32 && x >= 16 + bit * 24 && x < 32 + bit * 24)
                    p[0] = p[1] = p[2] = (frame & (1 << bit)) ? 255 : 0;
            }
            const int64_t end = std::llround((frame + 1) * 10000.0 * 48000 / 598261);
            std::vector<int16_t> audio(size_t(end - samples) * 2);
            for (int64_t n = samples; n < end; ++n)
            {
                audio[(n - samples) * 2] = std::sin(n * 6.283185307179586 * 440 / 48000) * 12000;
                audio[(n - samples) * 2 + 1] = std::sin(n * 6.283185307179586 * 880 / 48000) * 12000;
            }
            if (!writer.writeFrame(pixels.data(), 1280, audio.data(), end - samples))
            { std::cerr << writer.lastError() << "\n"; return 5; }
            samples = end;
            if (frame % 30 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(70));
        }
        if (!writer.close()) { std::cerr << writer.lastError() << "\n"; return 6; }
        return verify(argv[1], 180, 320, 192, 0) ? 0 : 7;
    }
}
