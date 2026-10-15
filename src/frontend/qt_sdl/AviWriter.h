/*
    Uncompressed AVI (BI_RGB 24-bit) writer for WideMelon.
    Copyright (C) 2026 WideMelon recording patch contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

class AviWriter
{
public:
    // File .avi, bottom-up BGR24 with rows padded to 4 bytes.
    bool open(const std::filesystem::path& file, int width, int height);
    bool writeFrame(const uint8_t* data, size_t len);
    void close();
    bool isOpen() const { return output.is_open(); }
    const std::string& lastError() const { return error; }
    uint64_t totalFrames() const { return framesTotal; }
    int partNumber() const { return part; }
    size_t bytesPerFrame() const { return imageSize; }
    ~AviWriter() { close(); }

private:
    bool openPart();
    void finishPart();
    bool fail(const std::string& reason);
    void fourcc(const char* chars);
    void le16(uint16_t value);
    void le32(uint32_t value);
    void patch32(std::streamoff offset, uint32_t value);
    std::streamoff position();

    std::filesystem::path target;
    std::ofstream output;
    std::vector<uint32_t> frameOffsets;
    uint64_t framesTotal = 0;
    uint32_t framesPart = 0;
    int width = 0;
    int height = 0;
    size_t imageSize = 0;
    int part = 0;
    std::streamoff riffSizePos = 0;
    std::streamoff hdrlSizePos = 0;
    std::streamoff strlSizePos = 0;
    std::streamoff moviSizePos = 0;
    std::streamoff moviListData = 0;
    std::streamoff avihCountPos = 0;
    std::streamoff strhCountPos = 0;
    std::string error;
};
