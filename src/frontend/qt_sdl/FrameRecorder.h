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
#include "glad/glad.h"

class FrameRecorder
{
public:
    enum class Screens { Top, Bottom, Both };
    bool start(const QString& filename, Screens selected, int topWidth, int topHeight);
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
