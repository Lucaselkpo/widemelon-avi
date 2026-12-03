// High-resolution 3D texture replacement.
// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "types.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace melonDS::TexReplace
{

// Texture packs name each file after the decoded DS texture:
//   <HASH16>_fmt<F>_<W>x<H>.png
// HASH16 is FNV-1a 64 over the top half of the straight RGBA8 image produced by
// Decode(). This is the naming used by the existing melonDS texture-replace
// fork, so packs dumped there or built offline from a ROM keep working here.

// VRAM sizes of GPU::VRAMFlat_Texture and GPU::VRAMFlat_TexPal.
constexpr u32 kTexVRAMSize = 512 * 1024;
constexpr u32 kPalVRAMSize = 128 * 1024;

// Where texture and palette bytes come from. Addresses are DS texture/palette
// VRAM addresses and may run past the end; readers wrap or remap them.
class Reader
{
public:
    virtual ~Reader() = default;
    virtual u8 Tex8(u32 addr) const = 0;
    virtual u16 Pal16(u32 addr) const = 0;
    u16 Tex16(u32 addr) const { return (u16)(Tex8(addr) | (Tex8(addr + 1) << 8)); }
};

// Reads GPU::VRAMFlat_Texture / GPU::VRAMFlat_TexPal style arrays.
class FlatVRAMReader : public Reader
{
public:
    FlatVRAMReader(const u8* tex, const u8* pal) : Tex(tex), Pal(pal) {}
    u8 Tex8(u32 addr) const override { return Tex[addr & (kTexVRAMSize - 1)]; }
    u16 Pal16(u32 addr) const override
    {
        return (u16)(Pal[addr & (kPalVRAMSize - 1)] | (Pal[(addr + 1) & (kPalVRAMSize - 1)] << 8));
    }
private:
    const u8* Tex;
    const u8* Pal;
};

// Decodes the texture selected by texparam/texpal into RGBA8 with straight
// alpha. 5-bit channels expand as (c<<3)|(c>>2) and 5-bit alpha as a*255/31.
// Returns false for "no texture".
bool Decode(const Reader& reader, u32 texparam, u32 texpal,
            std::vector<u8>& rgba, u32& width, u32& height);
bool Decode(const u8* texVRAM, const u8* palVRAM, u32 texparam, u32 texpal,
            std::vector<u8>& rgba, u32& width, u32& height);

u64 Hash(const u8* rgba, u32 width, u32 height);
std::string FileName(u64 hash, u32 format, u32 width, u32 height);

// Folder name for a cartridge game code: ASCII letters and digits are kept,
// anything else becomes '_'.
std::string GameFolderName(const char gameCode[4]);

struct Image
{
    u32 Width = 0;
    u32 Height = 0;
    std::vector<u8> RGBA;
};

// Finds replacement images on disk and writes dumps. Not thread-safe: owned by
// one renderer and used from its thread.
class Store
{
public:
    // directory is the per-game folder, e.g. <config>/textures/BW3P.
    // Replacements are read from it and dumps go to its "dump" subfolder.
    void Configure(bool replace, bool dump, const std::string& directory);
    void Clear();

    [[nodiscard]] bool Active() const noexcept { return (Replace || Dump) && !Directory.empty(); }
    [[nodiscard]] bool ReplaceEnabled() const noexcept { return Replace && !Directory.empty(); }

    // Returns the replacement for a decoded texture, or null if there is none.
    // When dumping is enabled the decoded texture is written once per name.
    std::shared_ptr<const Image> Resolve(const std::vector<u8>& rgba, u32 width, u32 height, u32 format);

private:
    bool Replace = false;
    bool Dump = false;
    std::string Directory;
    std::unordered_map<std::string, std::shared_ptr<const Image>> Loaded; // null = known missing
    std::unordered_set<std::string> Dumped;
    bool DumpDirReady = false;
};

}
