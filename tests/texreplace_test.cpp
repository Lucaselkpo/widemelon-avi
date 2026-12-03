// Texture replacement decoding, naming and lookup.
// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Expected hashes were produced by an independent decoder written against the
// texture-pack naming convention, so these tests pin pack compatibility.
#include "TexReplace.h"
#include "Platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace melonDS;

namespace melonDS::Platform
{
void Log(LogLevel, const char*, ...) {}

// Test images are stored as raw "W H" text followed by RGBA bytes.
bool LoadImageRGBA8(const std::string& path, u32& width, u32& height, std::vector<u8>& rgba)
{
    std::ifstream in(path, std::ios::binary);
    if (!(in >> width >> height)) return false;
    in.get();
    rgba.resize((size_t)width * height * 4);
    return (bool)in.read(reinterpret_cast<char*>(rgba.data()), (std::streamsize)rgba.size());
}

bool SaveImageRGBA8(const std::string& path, u32 width, u32 height, const u8* rgba)
{
    std::ofstream out(path, std::ios::binary);
    out << width << ' ' << height << '\n';
    out.write(reinterpret_cast<const char*>(rgba), (std::streamsize)width * height * 4);
    return (bool)out;
}
}

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void put16(std::vector<u8>& v, u32 addr, u16 value)
{
    v[addr] = value & 0xFF;
    v[addr + 1] = value >> 8;
}

static void put32(std::vector<u8>& v, u32 addr, u32 value)
{
    for (int i = 0; i < 4; i++) v[addr + i] = (value >> (8 * i)) & 0xFF;
}

static bool pixelIs(const std::vector<u8>& rgba, u32 width, u32 x, u32 y, u8 r, u8 g, u8 b, u8 a)
{
    const u8* p = &rgba[(y * width + x) * 4];
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

static u32 texParam(u32 addr8, u32 format, u32 wlog, u32 hlog)
{
    return addr8 | (wlog << 20) | (hlog << 23) | (format << 26);
}

int main()
{
    std::vector<u8> tex(TexReplace::kTexVRAMSize, 0), pal(TexReplace::kPalVRAMSize, 0);
    std::vector<u8> rgba;
    u32 w, h;

    CHECK(!TexReplace::Decode(tex.data(), pal.data(), 0, 0, rgba, w, h));

    // 8x8 4x4-compressed texture: one block per palette mode.
    const u16 colors[8] = {0x001F, 0x03E0, 0x7C00, 0x7FFF, 0x0010, 0x4210, 0x1234, 0x6F7B};
    const u32 texels[4] = {0xE4E4E4E4, 0x1B1B1B1B, 0xE4E4E4E4, 0x1B1B1B1B};
    const u16 info[4] = {0 << 14 | 0, 1 << 14 | 0, 2 << 14 | 2, 3 << 14 | 2};
    for (int i = 0; i < 8; i++) put16(pal, 2 * 16 + 2 * i, colors[i]);
    for (int i = 0; i < 4; i++)
    {
        put32(tex, 4 * i, texels[i]);
        put16(tex, 0x20000 + 2 * i, info[i]);
    }
    CHECK(TexReplace::Decode(tex.data(), pal.data(), texParam(0, 5, 0, 0), 2, rgba, w, h));
    CHECK(w == 8 && h == 8);
    CHECK(pixelIs(rgba, w, 0, 0, 255, 0, 0, 255));
    CHECK(pixelIs(rgba, w, 7, 7, 132, 0, 0, 255));
    CHECK(pixelIs(rgba, w, 3, 4, 222, 222, 222, 255));
    CHECK(TexReplace::FileName(TexReplace::Hash(rgba.data(), w, h), 5, w, h)
          == "9008D52729CB0123_fmt5_8x8.png");

    // 8x8 A3I5 texture at byte 0x100 with palette slot 1.
    std::fill(tex.begin(), tex.end(), 0);
    for (int i = 0; i < 32; i++) put16(pal, 16 + 2 * i, (u16)((i * 0x0421) & 0x7FFF));
    for (int i = 0; i < 64; i++) tex[0x100 + i] = (u8)((i * 37) & 0xFF);
    CHECK(TexReplace::Decode(tex.data(), pal.data(), texParam(0x20, 1, 0, 0), 1, rgba, w, h));
    CHECK(pixelIs(rgba, w, 5, 3, 140, 140, 140, 32));
    CHECK(TexReplace::FileName(TexReplace::Hash(rgba.data(), w, h), 1, w, h)
          == "C4934EBA543142EE_fmt1_8x8.png");

    const char code[4] = {'B', 'W', '3', 'P'};
    const char odd[4] = {'A', '/', '.', '\0'};
    CHECK(TexReplace::GameFolderName(code) == "BW3P");
    CHECK(TexReplace::GameFolderName(odd) == "A___");

    // Store: dumps once, finds replacements by name, remembers misses.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "widemelon_texreplace_test" / "BW3P";
    fs::remove_all(dir.parent_path());
    fs::create_directories(dir);

    TexReplace::Store store;
    CHECK(!store.Active());
    store.Configure(true, true, dir.u8string());
    CHECK(store.Active());

    const std::string name = TexReplace::FileName(TexReplace::Hash(rgba.data(), w, h), 1, w, h);
    CHECK(store.Resolve(rgba, w, h, 1) == nullptr);
    CHECK(fs::exists(dir / "dump" / name));

    const u8 big[16 * 16 * 4] = {};
    Platform::SaveImageRGBA8((dir / name).u8string(), 16, 16, big);
    CHECK(store.Resolve(rgba, w, h, 1) == nullptr); // a miss is cached
    store.Clear();
    auto image = store.Resolve(rgba, w, h, 1);
    CHECK(image && image->Width == 16 && image->Height == 16);
    CHECK(store.Resolve(rgba, w, h, 1) == image);

    store.Configure(false, false, dir.u8string());
    CHECK(!store.Active() && store.Resolve(rgba, w, h, 1) == nullptr);

    fs::remove_all(dir.parent_path());

    if (failures)
        std::fprintf(stderr, "%d check(s) failed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
