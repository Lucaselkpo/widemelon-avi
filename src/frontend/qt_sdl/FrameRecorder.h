/*
    Frame-accurate uncompressed AVI recording for WideMelon.
    Copyright (C) 2026 WideMelon recording patch contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#pragma once

#include <atomic>
#include <QMutex>
#include <QString>
#include <vector>
#include "AviWriter.h"
#include "Mp4Writer.h"
#include "glad/glad.h"

class FrameRecorder
{
public:
    enum class Screens { Top, Bottom, Both };
    enum class Format { AVI, MP4 };
    bool start(const QString& filename, Screens selected, int topWidth, int topHeight,
               Format format = Format::AVI);
    bool wantsAudio() const { return isRecording() && format == Format::MP4; }
    bool prepareFrame(const int16_t* stereo = nullptr, size_t audioFrames = 0);
    void stop();
    bool isRecording() const { return active.load(std::memory_order_acquire); }
    bool captureTexture(GLuint texture, int topWidth, int topHeight);
    QString lastError() const;
    ~FrameRecorder() { stop(); }

private:
    bool readLayer(GLuint texture, int layer, int x, int w, int h, uint8_t* output);
    void stopLocked();
    mutable QMutex mutex;
    std::atomic<bool> active {false};
    AviWriter writer;
    Mp4Writer mp4;
    Format format = Format::AVI;
    bool framePending = false;
    int bytesPerPixel = 3;
    std::vector<int16_t> audio;
    QString error;
    Screens mode = Screens::Top;
    int sourceWidth = 0;
    int sourceHeight = 0;
    int videoWidth = 0;
    int videoHeight = 0;
    int videoStride = 0;
    std::vector<uint8_t> pixels;
    std::vector<uint8_t> bottom;
};
