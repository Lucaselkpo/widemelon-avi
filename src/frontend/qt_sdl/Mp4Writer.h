// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// Offline H.264/AAC writer. Frame/sample counters are the only time source.
class Mp4Writer
{
public:
    Mp4Writer();
    ~Mp4Writer();
    bool open(const std::string& utf8Path, int width, int height);
    bool writeFrame(const uint8_t* bgra, size_t stride,
                    const int16_t* stereo, size_t audioFrames);
    bool close();
    const std::string& lastError() const { return error; }
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    std::string error;
};
