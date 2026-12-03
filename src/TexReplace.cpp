// High-resolution 3D texture replacement.
// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "TexReplace.h"

#include "Platform.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace melonDS::TexReplace
{

namespace
{

u16 ReadTex16(const u8* vram, u32 addr)
{
    addr &= kTexVRAMSize - 1;
    return (u16)(vram[addr] | (vram[(addr + 1) & (kTexVRAMSize - 1)] << 8));
}

u16 ReadPal16(const u8* vram, u32 addr)
{
    addr &= kPalVRAMSize - 1;
    return (u16)(vram[addr] | (vram[(addr + 1) & (kPalVRAMSize - 1)] << 8));
}

u16 Blend555(u16 c0, u16 c1, u32 w0, u32 w1, u32 den)
{
    u32 r = ((c0 & 0x1F) * w0 + (c1 & 0x1F) * w1) / den;
    u32 g = (((c0 >> 5) & 0x1F) * w0 + ((c1 >> 5) & 0x1F) * w1) / den;
    u32 b = (((c0 >> 10) & 0x1F) * w0 + ((c1 >> 10) & 0x1F) * w1) / den;
    return (u16)(r | (g << 5) | (b << 10));
}

// One texel, following the DS sampling rules for each format.
void Lookup(const u8* tex, const u8* pal, u32 texparam, u32 texpal,
            u32 width, u32 s, u32 t, u16& color, u8& alpha)
{
    u32 addr = (texparam & 0xFFFF) << 3;
    u8 alpha0 = (texparam & (1 << 29)) ? 0 : 31;

    switch ((texparam >> 26) & 0x7)
    {
    case 1: // A3I5
    {
        u8 px = tex[(addr + t * width + s) & (kTexVRAMSize - 1)];
        color = ReadPal16(pal, (texpal << 4) + ((px & 0x1F) << 1));
        alpha = ((px >> 3) & 0x1C) + (px >> 6);
        return;
    }
    case 2: // 4 colours
    {
        u8 px = tex[(addr + ((t * width + s) >> 2)) & (kTexVRAMSize - 1)];
        px = (px >> ((s & 0x3) << 1)) & 0x3;
        color = ReadPal16(pal, (texpal << 3) + (px << 1));
        alpha = px ? 31 : alpha0;
        return;
    }
    case 3: // 16 colours
    {
        u8 px = tex[(addr + ((t * width + s) >> 1)) & (kTexVRAMSize - 1)];
        px = (s & 0x1) ? (px >> 4) : (px & 0xF);
        color = ReadPal16(pal, (texpal << 4) + (px << 1));
        alpha = px ? 31 : alpha0;
        return;
    }
    case 4: // 256 colours
    {
        u8 px = tex[(addr + t * width + s) & (kTexVRAMSize - 1)];
        color = ReadPal16(pal, (texpal << 4) + (px << 1));
        alpha = px ? 31 : alpha0;
        return;
    }
    case 5: // 4x4 compressed
    {
        u32 vaddr = addr + ((t & 0x3FC) * (width >> 2)) + (s & 0x3FC) + (t & 0x3);
        vaddr &= kTexVRAMSize - 1;
        u32 slot1addr = 0x20000 + ((vaddr & 0x1FFFC) >> 1);
        if (vaddr >= 0x40000)
            slot1addr += 0x10000;

        u8 val = 0;
        if (vaddr < 0x20000 || vaddr >= 0x40000)
            val = (u8)(tex[vaddr] >> (2 * (s & 0x3)));

        u16 palinfo = ReadTex16(tex, slot1addr);
        u32 base = (texpal << 4) + ((palinfo & 0x3FFF) << 2);
        u32 mode = palinfo >> 14;
        u16 c0 = ReadPal16(pal, base);
        u16 c1 = ReadPal16(pal, base + 2);

        alpha = 31;
        switch (val & 0x3)
        {
        case 0: color = c0; return;
        case 1: color = c1; return;
        case 2:
            if (mode == 1) color = Blend555(c0, c1, 1, 1, 2);
            else if (mode == 3) color = Blend555(c0, c1, 5, 3, 8);
            else color = ReadPal16(pal, base + 4);
            return;
        default:
            if (mode == 2) color = ReadPal16(pal, base + 6);
            else if (mode == 3) color = Blend555(c0, c1, 3, 5, 8);
            else { color = 0; alpha = 0; }
            return;
        }
    }
    case 6: // A5I3
    {
        u8 px = tex[(addr + t * width + s) & (kTexVRAMSize - 1)];
        color = ReadPal16(pal, (texpal << 4) + ((px & 0x7) << 1));
        alpha = px >> 3;
        return;
    }
    case 7: // direct colour
        color = ReadTex16(tex, addr + ((t * width + s) << 1));
        alpha = (color & 0x8000) ? 31 : 0;
        return;
    default:
        color = 0;
        alpha = 0;
        return;
    }
}

u8 Expand5(u32 c)
{
    return (u8)((c << 3) | (c >> 2));
}

}

bool Decode(const u8* texVRAM, const u8* palVRAM, u32 texparam, u32 texpal,
            std::vector<u8>& rgba, u32& width, u32& height)
{
    if (((texparam >> 26) & 0x7) == 0)
        return false;

    width = 8u << ((texparam >> 20) & 0x7);
    height = 8u << ((texparam >> 23) & 0x7);
    rgba.resize((size_t)width * height * 4);

    u8* out = rgba.data();
    for (u32 t = 0; t < height; t++)
    {
        for (u32 s = 0; s < width; s++)
        {
            u16 color;
            u8 alpha;
            Lookup(texVRAM, palVRAM, texparam, texpal, width, s, t, color, alpha);
            *out++ = Expand5(color & 0x1F);
            *out++ = Expand5((color >> 5) & 0x1F);
            *out++ = Expand5((color >> 10) & 0x1F);
            *out++ = (u8)((alpha * 255) / 31);
        }
    }
    return true;
}

u64 Hash(const u8* rgba, u32 width, u32 height)
{
    u64 hash = 1469598103934665603ULL;
    const u32 rows = height >= 2 ? height / 2 : height;
    const size_t n = (size_t)width * rows * 4;
    for (size_t i = 0; i < n; i++)
    {
        hash ^= rgba[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string FileName(u64 hash, u32 format, u32 width, u32 height)
{
    char name[64];
    std::snprintf(name, sizeof(name), "%016" PRIX64 "_fmt%u_%ux%u.png", hash, format, width, height);
    return name;
}

std::string GameFolderName(const char gameCode[4])
{
    std::string name;
    for (int i = 0; i < 4; i++)
    {
        const char c = gameCode[i];
        const bool safe = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        name.push_back(safe ? c : '_');
    }
    return name;
}

void Store::Configure(bool replace, bool dump, const std::string& directory)
{
    if (replace == Replace && dump == Dump && directory == Directory)
        return;

    Replace = replace;
    Dump = dump;
    Directory = directory;
    Clear();
}

void Store::Clear()
{
    Loaded.clear();
    Dumped.clear();
    DumpDirReady = false;
}

std::shared_ptr<const Image> Store::Resolve(const std::vector<u8>& rgba, u32 width, u32 height, u32 format)
{
    if (!Active())
        return nullptr;

    const std::string name = FileName(Hash(rgba.data(), width, height), format, width, height);
    namespace fs = std::filesystem;

    if (Dump && Dumped.insert(name).second)
    {
        std::error_code ec;
        const fs::path dumpDir = fs::u8path(Directory) / "dump";
        if (!DumpDirReady)
            DumpDirReady = fs::create_directories(dumpDir, ec) || fs::is_directory(dumpDir, ec);
        const fs::path target = dumpDir / name;
        if (DumpDirReady && !fs::exists(target, ec))
        {
            if (!Platform::SaveImageRGBA8(target.u8string(), width, height, rgba.data()))
                Platform::Log(Platform::LogLevel::Warn, "TexReplace: could not write %s\n", target.u8string().c_str());
        }
    }

    if (!Replace)
        return nullptr;

    auto it = Loaded.find(name);
    if (it != Loaded.end())
        return it->second;

    std::shared_ptr<Image> image;
    std::error_code ec;
    const fs::path source = fs::u8path(Directory) / name;
    if (fs::is_regular_file(source, ec))
    {
        auto loaded = std::make_shared<Image>();
        if (Platform::LoadImageRGBA8(source.u8string(), loaded->Width, loaded->Height, loaded->RGBA)
            && loaded->Width > 0 && loaded->Height > 0
            && loaded->RGBA.size() == (size_t)loaded->Width * loaded->Height * 4)
        {
            image = std::move(loaded);
        }
        else
        {
            Platform::Log(Platform::LogLevel::Warn, "TexReplace: could not load %s\n", source.u8string().c_str());
        }
    }

    Loaded.emplace(name, image);
    return image;
}

}
