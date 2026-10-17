// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "FrameRecorder.h"
#include "WideMelon.h"
#include <QCoreApplication>
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>

static void* proc(const char* name) { return dlsym(RTLD_DEFAULT, name); }

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2 || WideMelon::Width() != 448) return 1;
    const CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile,
        static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_3_2_Core), static_cast<CGLPixelFormatAttribute>(0)};
    CGLPixelFormatObj pixelFormat = nullptr;
    CGLContextObj context = nullptr;
    GLint formats = 0;
    if (CGLChoosePixelFormat(attributes, &pixelFormat, &formats) != kCGLNoError || !pixelFormat ||
        CGLCreateContext(pixelFormat, nullptr, &context) != kCGLNoError) return 2;
    if (CGLSetCurrentContext(context) != kCGLNoError || !gladLoadGLLoader(proc)) return 3;
    std::vector<uint8_t> pixels(448 * 192 * 2 * 4, 0);
    for (int layer = 0; layer < 2; ++layer) for (int y = 0; y < 192; ++y) for (int x = 0; x < 448; ++x)
    {
        auto* p = pixels.data() + ((layer * 192 + y) * 448 + x) * 4;
        p[0] = layer ? 255 : 0; p[2] = layer ? 0 : 255; p[3] = 255;
        if (layer && (x < 96 || x >= 352)) { p[0] = 0; p[1] = p[2] = 255; }
    }
    GLuint texture; glGenTextures(1, &texture); glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 448, 192, 2, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
    const FrameRecorder::Screens modes[] = {FrameRecorder::Screens::Top, FrameRecorder::Screens::Bottom, FrameRecorder::Screens::Both};
    const char* names[] = {"top", "bottom", "both"};
    for (int kind = 0; kind < 2; ++kind) for (int mode = 0; mode < 3; ++mode)
    {
        const bool mp4 = kind == 1;
        QString path = QString::fromUtf8(argv[1]) + "/capture_" + names[mode] + (mp4 ? ".mp4" : ".avi");
        FrameRecorder recorder;
        if (!recorder.start(path, modes[mode], 448, 192, mp4 ? FrameRecorder::Format::MP4 : FrameRecorder::Format::AVI))
        { std::cerr << recorder.lastError().toStdString(); return 4; }
        int64_t samples = 0;
        for (int frame = 0; frame < 18; ++frame)
        {
            const int64_t end = std::llround((frame + 1) * 10000.0 * 48000 / 598261);
            std::vector<int16_t> audio(size_t(end - samples) * 2);
            for (int64_t n = samples; n < end; ++n)
                audio[(n - samples) * 2] = audio[(n - samples) * 2 + 1] = std::sin(n * 6.283185307179586 * 440 / 48000) * 12000;
            if (!recorder.prepareFrame(mp4 ? audio.data() : nullptr, mp4 ? audio.size() / 2 : 0) ||
                !recorder.captureTexture(texture, 448, 192)) return 5;
            // Additional window paints must never create duplicate movie frames.
            if (recorder.captureTexture(texture, 448, 192) || !recorder.isRecording()) return 6;
            samples = end;
        }
        recorder.stop();
        if (!recorder.lastError().isEmpty()) { std::cerr << recorder.lastError().toStdString(); return 7; }
        if (!mp4)
        {
            std::ifstream file(path.toStdString(), std::ios::binary);
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), {});
            const uint8_t marker[] = {'0','0','d','b'};
            auto chunk = std::search(bytes.begin(), bytes.end(), marker, marker + 4);
            if (chunk == bytes.end()) return 8;
            const size_t start = chunk - bytes.begin() + 8;
            const int width = mode == 1 ? 256 : 448, height = mode == 2 ? 384 : 192;
            const int stride = ((width * 3 + 3) / 4) * 4;
            auto top = bytes.data() + start + (height - 1) * stride + width / 2 * 3;
            auto bottom = bytes.data() + start + width / 2 * 3;
            if (top[mode == 1 ? 0 : 2] != 255 || bottom[mode == 0 ? 2 : 0] != 255) return 9;
        }
    }
    glDeleteTextures(1, &texture);
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
    CGLDestroyPixelFormat(pixelFormat);
    std::cout << "AVI/MP4 top, bottom, both: correct order, crop and one frame per emulation step\n";
}
