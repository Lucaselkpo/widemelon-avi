// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WIDEMELON_WINX_CAPTURE_H
#define WIDEMELON_WINX_CAPTURE_H

#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>
#include "types.h"

namespace melonDS::WinxCapture
{
// Process-wide capture profile, opt-in unless built as a capture distribution.
// Existing DS mirrors and the DTCM/ARM7
// areas retain their original mapping; only this unused address window expands.
inline bool Enabled() noexcept
{
    static const bool enabled = [] {
        const char* value = std::getenv("WIDEMELON_WINX_L0");
        // A dedicated app bundle can enable the profile without a launcher.
        // Explicit environment values still override the distribution default.
#if defined(WIDEMELON_WINX_L0_DEFAULT) && WIDEMELON_WINX_L0_DEFAULT
        if (!value) return true;
#endif
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
}

constexpr u32 ResourceStart = 0x02800000;
constexpr u32 ResourceEnd = 0x02E00000;
constexpr u32 PolygonCapacity = 16384;
constexpr u32 VertexCapacity = 49152;

// Additional ARM9/bus and geometry work per video tick. The ARM7, audio,
// scanlines and system timers retain their original clock. Explicitly scoped
// to the DS capture profile; DSi clock switching keeps its native semantics.
inline u32 PowerShift() noexcept
{
    static const u32 shift = [] {
        const char* value = std::getenv("WIDEMELON_WINX_POWER");
        if (!value) return 3u; // Eight times the native work budget for L0.
        if (std::strcmp(value, "2") == 0) return 1u;
        if (std::strcmp(value, "4") == 0) return 2u;
        if (std::strcmp(value, "8") == 0) return 3u;
        if (std::strcmp(value, "16") == 0) return 4u;
        return 0u;
    }();
    return Enabled() ? shift : 0;
}

inline u32 PowerShift(int consoleType) noexcept
{
    return consoleType == 0 ? PowerShift() : 0;
}

inline u32 RAMMask(u32 address, u32 nativeMask) noexcept
{
    return Enabled() && address >= ResourceStart && address < ResourceEnd
        ? 0x00FFFFFF : nativeMask;
}

// Immutable snapshots of the TEX0 compressed data. Palette addresses remain
// unique DS addresses and identify which resource owns an aliased texture.
struct CompressedView
{
    const u8* Pixels = nullptr;
    const u8* Indices = nullptr;
    const u8* Palette = nullptr;
    u32 PaletteSize = 0;
    u16 ReadPalette(u32 offset) const noexcept
    {
        return offset < PaletteSize && PaletteSize - offset >= 2
            ? u16(Palette[offset]) | (u16(Palette[offset + 1]) << 8) : 0;
    }
};

class TextureBank
{
    struct Entry
    {
        u32 PaletteBase;
        std::vector<u8> Pixels, Indices, Palette;
    };
    std::vector<Entry> Entries;
    u64 Version = 0;
public:
    u64 Generation() const noexcept { return Version; }
    void Reset() noexcept { Entries.clear(); ++Version; }

    bool Register(const u8* ram, size_t ramSize, u32 texAddress)
    {
        if (!Enabled() || texAddress < ResourceStart || texAddress >= ResourceEnd)
            return false;
        const size_t pos = texAddress & 0x00FFFFFF;
        if (pos > ramSize || ramSize - pos < 0x3C) return false;
        const u8* tex = ram + pos;
        auto read16 = [&](u32 off) { return u32(tex[off]) | (u32(tex[off+1]) << 8); };
        auto read32 = [&](u32 off) { return read16(off) | (read16(off+2) << 16); };
        if (std::memcmp(tex, "TEX0", 4) != 0) return false;
        const u32 size = read16(0x1C) * 8;
        const u32 paletteSize = read16(0x30) * 8;
        if (!paletteSize) return false;
        const u32 pixels = read32(0x24), indices = read32(0x28), palette = read32(0x38);
        const u32 paletteBase = (read32(0x2C) & 0xFFFF) * 8;
        const size_t available = std::min<size_t>(ramSize - pos, ResourceEnd - texAddress);
        auto valid = [&](u32 off, u32 len) { return off <= available && len <= available - off; };
        if (!valid(pixels, size) || !valid(indices, size / 2) || !valid(palette, paletteSize)
            || paletteBase >= 0x20000 || paletteSize > 0x20000 - paletteBase)
            return false;
        Entry entry {paletteBase,
            {tex + pixels, tex + pixels + size},
            {tex + indices, tex + indices + size / 2},
            {tex + palette, tex + palette + paletteSize}};
        Entries.erase(std::remove_if(Entries.begin(), Entries.end(), [&](const Entry& old) {
            return paletteBase < old.PaletteBase + old.Palette.size()
                && old.PaletteBase < paletteBase + paletteSize;
        }), Entries.end());
        Entries.push_back(std::move(entry));
        ++Version;
        return true;
    }

    CompressedView FindPalette(u32 address) const noexcept
    {
        for (const auto& entry : Entries)
        {
            if (address < entry.PaletteBase || address - entry.PaletteBase >= entry.Palette.size())
                continue;
            const u32 offset = address - entry.PaletteBase;
            return {nullptr, nullptr, entry.Palette.data() + offset, u32(entry.Palette.size() - offset)};
        }
        return {};
    }

    CompressedView Find(u32 paletteAddress, u32 textureOffset, u32 textureSize) const noexcept
    {
        for (const auto& entry : Entries)
        {
            if (paletteAddress < entry.PaletteBase
                || paletteAddress - entry.PaletteBase >= entry.Palette.size()
                || textureOffset > entry.Pixels.size()
                || textureSize > entry.Pixels.size() - textureOffset)
                continue;
            const u32 paletteOffset = paletteAddress - entry.PaletteBase;
            return {entry.Pixels.data() + textureOffset,
                entry.Indices.data() + textureOffset / 2,
                entry.Palette.data() + paletteOffset,
                u32(entry.Palette.size() - paletteOffset)};
        }
        return {};
    }
};

}
#endif
