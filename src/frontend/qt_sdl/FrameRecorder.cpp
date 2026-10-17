/*
    Frame-accurate uncompressed AVI recording for WideMelon.
    Copyright (C) 2026 WideMelon recording patch contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "FrameRecorder.h"
#include "WideMelon.h"
#include <QMutexLocker>
#include <QFile>
#include <QDebug>
#include <algorithm>
#include <cstring>

static int strideBgr24(int width) { return ((width * 3 + 3) / 4) * 4; }

// GL texture row 0 is the TOP of the emulated DS screen, whereas a positive-
// height BMP/DIB AVI expects its first stored row to be the BOTTOM. Flip each
// 192-line screen independently, preserving top-over-bottom video order.
static void flipRows(uint8_t* base, int stride, int height)
{
    std::vector<uint8_t> tmp(static_cast<size_t>(stride), 0);
    for (int y = 0; y < height / 2; ++y)
    {
        uint8_t* a = base + size_t(y) * stride;
        uint8_t* b = base + size_t(height - 1 - y) * stride;
        std::memcpy(tmp.data(), a, size_t(stride));
        std::memcpy(a, b, size_t(stride));
        std::memcpy(b, tmp.data(), size_t(stride));
    }
}

bool FrameRecorder::start(const QString& filename, Screens selected, int topWidth, int topHeight, Format selectedFormat)
{
    QMutexLocker lock(&mutex);
    if (active.load(std::memory_order_relaxed)) return false;
    error.clear();
    if (topWidth < 256 || topWidth > 8192 || topHeight <= 0 || topHeight > 8192 ||
        topWidth % (WideMelon::Width()) != 0)
    {
        error = "Invalid widescreen framebuffer dimensions";
        return false;
    }
    mode = selected;
    format = selectedFormat;
    framePending = false;
    audio.clear();
    bytesPerPixel = format == Format::MP4 ? 4 : 3;
    sourceWidth = topWidth;
    sourceHeight = topHeight;
    const int scale = sourceWidth / WideMelon::Width();
    videoWidth = selected == Screens::Bottom ? 256 * scale : sourceWidth;
    videoHeight = selected == Screens::Both ? topHeight * 2 : topHeight;
    videoStride = format == Format::MP4 ? videoWidth * 4 : strideBgr24(videoWidth);
    if (uint64_t(videoStride) * videoHeight > 1024ull * 1024 * 512)
    {
        error = "Recorded frames would exceed the size safety limit";
        return false;
    }
    pixels.assign(size_t(videoStride) * videoHeight, 0);
    bottom.assign(size_t(format == Format::MP4 ? 256 * scale * 4 : strideBgr24(256 * scale)) * topHeight, 0);
    if (format == Format::MP4)
    {
        if (!mp4.open(filename.toUtf8().toStdString(), videoWidth, videoHeight))
        { error = QString::fromStdString(mp4.lastError()); return false; }
        active.store(true, std::memory_order_release);
        return true;
    }
#ifdef _WIN32
    const std::filesystem::path path(filename.toStdWString());
#else
    const std::filesystem::path path(QFile::encodeName(filename).toStdString());
#endif
    if (!writer.open(path, videoWidth, videoHeight))
    {
        error = QString::fromStdString(writer.lastError());
        return false;
    }
    active.store(true, std::memory_order_release);
    return true;
}

void FrameRecorder::stopLocked()
{
    active.store(false, std::memory_order_release);
    framePending = false;
    audio.clear();
    if (format == Format::MP4)
    {
        mp4.close();
        if (!mp4.lastError().empty()) error = QString::fromStdString(mp4.lastError());
    }
    else
    {
        writer.close();
        if (!writer.lastError().empty()) error = QString::fromStdString(writer.lastError());
    }
}

bool FrameRecorder::prepareFrame(const int16_t* stereo, size_t count)
{
    QMutexLocker lock(&mutex);
    if (!active.load(std::memory_order_relaxed)) return false;
    if (framePending || count > 96000 || (count && !stereo))
    {
        error = "An emulated frame could not be captured. Recording stopped without silently skipping it.";
        stopLocked();
        return false;
    }
    audio.clear();
    if (format == Format::MP4 && count) audio.assign(stereo, stereo + count * 2);
    framePending = true;
    return true;
}
void FrameRecorder::stop()
{
    QMutexLocker lock(&mutex);
    stopLocked();
}
QString FrameRecorder::lastError() const
{
    QMutexLocker lock(&mutex);
    return error;
}

bool FrameRecorder::readLayer(GLuint tex, int layer, int x, int w, int h, uint8_t* out)
{
    glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex, 0, layer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    glReadPixels(x, 0, w, h, format == Format::MP4 ? GL_BGRA : GL_BGR, GL_UNSIGNED_BYTE, out);
    return glGetError() == GL_NO_ERROR;
}

bool FrameRecorder::captureTexture(GLuint texture, int topWidth, int topHeight)
{
    if (!active.load(std::memory_order_acquire)) return false;
    QMutexLocker lock(&mutex);
    if (!active.load(std::memory_order_relaxed)) return false;
    if (!framePending) return false; // UI refreshes and shader compilation are not emulated frames.
    framePending = false;
    if (!texture || topWidth != sourceWidth || topHeight != sourceHeight)
    {
        error = "Framebuffer size changed during recording";
        stopLocked();
        return false;
    }
    // Save all OpenGL pack/read state. The texture is generated by the emulator
    // before window composition; it is not a desktop/window screenshot.
    GLint oldFbo = 0, oldRead = 0, oldPbo = 0, oldPackAlign = 0;
    GLint oldRowLen = 0, oldSkipPixels = 0, oldSkipRows = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_READ_BUFFER, &oldRead);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &oldPbo);
    glGetIntegerv(GL_PACK_ALIGNMENT, &oldPackAlign);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &oldRowLen);
    glGetIntegerv(GL_PACK_SKIP_PIXELS, &oldSkipPixels);
    glGetIntegerv(GL_PACK_SKIP_ROWS, &oldSkipRows);

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    bool ok = true;
    const int scale = sourceWidth / WideMelon::Width();
    const int botWidth = 256 * scale;

    if (mode == Screens::Top)
        ok = readLayer(texture, 0, 0, sourceWidth, sourceHeight, pixels.data());
    else if (mode == Screens::Bottom)
        ok = readLayer(texture, 1, (sourceWidth - botWidth) / 2, botWidth,
                       sourceHeight, pixels.data());
    else
    {
        std::fill(pixels.begin(), pixels.end(), uint8_t(0));
        // MP4 uses top-down BGRA. Positive-height AVI uses bottom-up BGR24.
        ok = readLayer(texture, 1, (sourceWidth - botWidth) / 2, botWidth,
                       sourceHeight, bottom.data());
        if (ok)
        {
            const int bottomStride = format == Format::MP4 ? botWidth * 4 : strideBgr24(botWidth);
            const int margin = (sourceWidth - botWidth) / 2;
            const int bottomOffset = format == Format::MP4 ? sourceHeight : 0;
            const int topOffset = format == Format::MP4 ? 0 : sourceHeight;
            for (int row = 0; row < sourceHeight; ++row)
                std::memcpy(pixels.data() + size_t(row + bottomOffset) * videoStride + size_t(margin) * bytesPerPixel,
                            bottom.data() + size_t(row) * bottomStride, size_t(botWidth) * bytesPerPixel);
            ok = readLayer(texture, 0, 0, sourceWidth, sourceHeight,
                           pixels.data() + size_t(topOffset) * videoStride);
        }
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, oldPbo);
    glPixelStorei(GL_PACK_ALIGNMENT, oldPackAlign);
    glPixelStorei(GL_PACK_ROW_LENGTH, oldRowLen);
    glPixelStorei(GL_PACK_SKIP_PIXELS, oldSkipPixels);
    glPixelStorei(GL_PACK_SKIP_ROWS, oldSkipRows);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, oldFbo);
    glReadBuffer(oldRead);
    glDeleteFramebuffers(1, &fbo);

    if (ok && format == Format::AVI)
    {
        flipRows(pixels.data(), videoStride, sourceHeight);
        if (mode == Screens::Both)
            flipRows(pixels.data() + size_t(sourceHeight) * videoStride, videoStride, sourceHeight);
    }
    const bool written = ok && (format == Format::MP4
        ? mp4.writeFrame(pixels.data(), videoStride, audio.data(), audio.size() / 2)
        : writer.writeFrame(pixels.data(), pixels.size()));
    if (!written)
    {
        error = ok ? QString::fromStdString(format == Format::MP4 ? mp4.lastError() : writer.lastError())
                   : "OpenGL framebuffer readback failed";
        qWarning() << "WideMelon recorder:" << error;
        stopLocked();
        return false;
    }
    return true;
}
