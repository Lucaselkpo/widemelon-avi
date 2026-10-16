// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "WinxCapture.h"
#include <cassert>
#include <cstdint>
#include <cstdlib>

int main(int argc, char** argv)
{
    using namespace melonDS;
    const bool enabled = argc > 1 && std::atoi(argv[1]) == 1;
    if (WinxCapture::Enabled() != enabled) return 1;
    constexpr u32 native = 0x003FFFFF;
    const u32 addresses[] = {
        0x02000000, 0x023FFFFF, 0x02400000, 0x027E0000, 0x027FFFFF,
        0x02800000, 0x02800004, 0x02DFFFFF, 0x02E00000, 0x02FFFFFF
    };
    for (u32 address : addresses)
    {
        const bool extended = enabled && address >= 0x02800000 && address < 0x02E00000;
        const u32 expected = address & (extended ? 0x00FFFFFF : native);
        if ((address & WinxCapture::RAMMask(address, native)) != expected) return 2;
        // Existing DSi RAM mapping is unaffected by the capture profile.
        if (WinxCapture::RAMMask(address, 0x00FFFFFF) != 0x00FFFFFF) return 3;
    }
    if (enabled && (0x02800000 & WinxCapture::RAMMask(0x02800000, native)) == 0) return 4;
    static_assert(WinxCapture::ResourceEnd - WinxCapture::ResourceStart == 6 * 1024 * 1024);
    // A strip can reuse at most two preceding vertices per polygon. Check that
    // the edge index partition accommodates that worst case without overlap.
    static_assert(WinxCapture::PolygonCapacity * 10 >=
        2 * (WinxCapture::VertexCapacity + 2 * WinxCapture::PolygonCapacity));
    static_assert(WinxCapture::PolygonCapacity * 10 > UINT16_MAX);
    const u32 lastRendererIndex = WinxCapture::PolygonCapacity * 10 - 1;
    if (lastRendererIndex <= UINT16_MAX) return 5;
    std::vector<u8> ram(0x1000000, 0);
    const u32 pos = 0x800000;
    auto word = [&](u32 off, u32 value) {
        for (u32 byte = 0; byte < 4; ++byte) ram[pos + off + byte] = value >> (byte * 8);
    };
    std::memcpy(ram.data() + pos, "TEX0", 4);
    word(0x1C, 2); // 16 bytes of texels and 8 bytes of block indices
    word(0x24, 0x40); word(0x28, 0x50);
    word(0x2C, 0x2000); // palette address 0x10000, beyond native game arena
    word(0x30, 2); word(0x38, 0x58);
    ram[pos + 0x40] = 0xA5;
    ram[pos + 0x50] = 0x78;
    ram[pos + 0x58] = 0x34; ram[pos + 0x59] = 0x12;
    WinxCapture::TextureBank bank;
    if (bank.Register(ram.data(), ram.size(), 0x02800000) != enabled) return 6;
    if (enabled)
    {
        auto view = bank.Find(0x10000, 0, 16);
        if (!view.Pixels || view.Pixels[0] != 0xA5 || view.Indices[0] != 0x78
            || view.ReadPalette(0) != 0x1234 || view.ReadPalette(16) != 0) return 7;
        if (bank.Find(0x10010, 0, 16).Pixels || bank.Find(0x10000, 8, 16).Pixels) return 8;
        // Snapshots must survive the resource heap being freed and reused.
        ram[pos + 0x40] = 0x42;
        if (view.Pixels[0] != 0xA5) return 9;
        if (!bank.Register(ram.data(), ram.size(), 0x02800000)
            || bank.Find(0x10000, 0, 16).Pixels[0] != 0x42) return 10;
        // Truncated pointers and block offsets must be rejected.
        word(0x24, 0xFFFFFFFF);
        if (bank.Register(ram.data(), ram.size(), 0x02800000)
            || bank.Register(ram.data(), 0x800020, 0x02800000)) return 11;
        bank.Reset();
        if (bank.FindPalette(0x10000).Palette) return 12;
    }
    return 0;
}
