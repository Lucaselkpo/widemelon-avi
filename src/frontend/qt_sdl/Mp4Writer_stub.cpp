// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Writer.h"
struct Mp4Writer::Impl {};
Mp4Writer::Mp4Writer() = default;
Mp4Writer::~Mp4Writer() = default;
bool Mp4Writer::open(const std::string&, int, int)
{
    error = "Native MP4 recording is available in the macOS distribution.";
    return false;
}
bool Mp4Writer::writeFrame(const uint8_t*, size_t, const int16_t*, size_t) { return false; }
bool Mp4Writer::close() { return true; }
