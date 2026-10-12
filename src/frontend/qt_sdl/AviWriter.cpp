/*
    Uncompressed AVI (BI_RGB 24-bit) writer for WideMelon.
    Copyright (C) 2026 WideMelon recording patch contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "AviWriter.h"
#include <algorithm>
#include <limits>

namespace {
// The AVI v1 RIFF chunks have 32-bit sizes. Split long captures before 1 GiB.
constexpr uint64_t MaxPartBytes = 1024ull * 1024 * 1024;
constexpr uint32_t Rate = 598261; // Nintendo DS nominal ~59.8261 FPS
constexpr uint32_t Scale = 10000;
}

bool AviWriter::fail(const std::string& reason)
{
    error = reason;
    return false;
}
void AviWriter::fourcc(const char* chars) { output.write(chars, 4); }
void AviWriter::le16(uint16_t v)
{
    const char b[] = {char(v & 255), char((v >> 8) & 255)};
    output.write(b, 2);
}
void AviWriter::le32(uint32_t v)
{
    const char b[] = {char(v & 255), char((v >> 8) & 255),
                      char((v >> 16) & 255), char((v >> 24) & 255)};
    output.write(b, 4);
}
std::streamoff AviWriter::position() { return static_cast<std::streamoff>(output.tellp()); }
void AviWriter::patch32(std::streamoff offset, uint32_t v)
{
    const auto old = output.tellp();
    output.seekp(offset);
    le32(v);
    output.seekp(old);
}

bool AviWriter::open(const std::filesystem::path& file, int w, int h)
{
    close();
    error.clear();
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return fail("Invalid AVI dimensions");
    const uint64_t rowBytes = ((uint64_t(w) * 3 + 3) / 4) * 4;
    const uint64_t size = rowBytes * uint64_t(h);
    if (!size || size > MaxPartBytes / 2 || size > uint64_t(std::numeric_limits<uint32_t>::max()))
        return fail("AVI frame too large");
    target = file;
    width = w;
    height = h;
    imageSize = static_cast<size_t>(size);
    framesTotal = 0;
    part = 0;
    return openPart();
}

bool AviWriter::openPart()
{
    std::filesystem::path name = target;
    if (part > 0)
        name = target.parent_path() /
            (target.stem().wstring() + L"_part" +
             (part < 10 ? L"00" : part < 100 ? L"0" : L"") +
             std::to_wstring(part + 1) + target.extension().wstring());
    output.open(name, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!output) return fail("Cannot create AVI output file");
    frameOffsets.clear();
    framesPart = 0;

    fourcc("RIFF"); riffSizePos = position(); le32(0); fourcc("AVI ");
    fourcc("LIST"); hdrlSizePos = position(); le32(0); fourcc("hdrl");
    fourcc("avih"); le32(56);
    le32(16715); // dwMicroSecPerFrame
    le32(static_cast<uint32_t>(std::min<uint64_t>(uint64_t(imageSize) * 60, UINT32_MAX)));
    le32(0); le32(0x10); // dwPaddingGranularity, AVIF_HASINDEX
    avihCountPos = position(); le32(0);
    le32(0); le32(1); le32(static_cast<uint32_t>(imageSize));
    le32(width); le32(height);
    for (int i = 0; i < 4; ++i) le32(0);

    fourcc("LIST"); strlSizePos = position(); le32(0); fourcc("strl");
    fourcc("strh"); le32(56);
    fourcc("vids"); fourcc("DIB ");
    le32(0); le16(0); le16(0); // flags, priority, language
    le32(0); le32(Scale); le32(Rate); le32(0);
    strhCountPos = position(); le32(0);
    le32(static_cast<uint32_t>(imageSize)); le32(0xFFFFFFFF); le32(0);
    le16(0); le16(0); le16(static_cast<uint16_t>(width)); le16(static_cast<uint16_t>(height));

    fourcc("strf"); le32(40); le32(40);
    le32(width); le32(height); le16(1); le16(24);
    le32(0); // BI_RGB (uncompressed)
    le32(static_cast<uint32_t>(imageSize));
    le32(0); le32(0); le32(0); le32(0);

    const auto endHdrl = position();
    patch32(strlSizePos, static_cast<uint32_t>(endHdrl - (strlSizePos + 4)));
    patch32(hdrlSizePos, static_cast<uint32_t>(endHdrl - (hdrlSizePos + 4)));
    fourcc("LIST"); moviSizePos = position(); le32(0);
    moviListData = position(); fourcc("movi");
    return output.good() || fail("Cannot write AVI headers");
}

bool AviWriter::writeFrame(const uint8_t* data, size_t len)
{
    if (!output.is_open()) return fail("AVI not open");
    if (!data || len != imageSize) return fail("Incorrect AVI frame buffer size");
    // Account for frame chunk, padding and future idx1 entries.
    if (uint64_t(position()) + imageSize + 24 + uint64_t(frameOffsets.size() + 1) * 16 > MaxPartBytes)
    {
        finishPart();
        if (!error.empty()) return false;
        ++part;
        if (!openPart()) return false;
    }
    const auto chunkPos = position();
    const auto rel = chunkPos - moviListData;
    if (rel < 0 || uint64_t(rel) > UINT32_MAX) return fail("AVI index offset overflow");
    frameOffsets.push_back(static_cast<uint32_t>(rel));
    fourcc("00db"); le32(static_cast<uint32_t>(len));
    output.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
    if (len & 1) output.put(0);
    if (!output) return fail("Could not write AVI video frame (disk full?)");
    ++framesPart;
    ++framesTotal;
    return true;
}

void AviWriter::finishPart()
{
    if (!output.is_open()) return;
    if (!output.good())
    {
        fail("AVI output failed before finalization");
        output.close();
        return;
    }
    const auto endMovi = position();
    patch32(moviSizePos, static_cast<uint32_t>(endMovi - (moviSizePos + 4)));
    fourcc("idx1"); le32(static_cast<uint32_t>(frameOffsets.size() * 16));
    for (uint32_t off : frameOffsets)
    {
        fourcc("00db"); le32(0x10); // keyframe
        le32(off); le32(static_cast<uint32_t>(imageSize));
    }
    const auto endFile = position();
    patch32(avihCountPos, framesPart);
    patch32(strhCountPos, framesPart);
    patch32(riffSizePos, static_cast<uint32_t>(endFile - 8));
    output.flush();
    if (!output.good()) fail("Could not finalize AVI (disk full?)");
    output.close();
}
void AviWriter::close() { finishPart(); }
