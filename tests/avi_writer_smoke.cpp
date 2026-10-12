/*
    Minimal standalone smoke test for the uncompressed AVI writer.
    Compile with g++ -std=c++17 tests/avi_writer_smoke.cpp
    src/frontend/qt_sdl/AviWriter.cpp -o avi_smoke
    Copyright (C) 2026 WideMelon recording patch contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "../src/frontend/qt_sdl/AviWriter.h"
#include <cstdint>
#include <vector>
#include <iostream>

int main(int argc, char** argv)
{
    if (argc != 2) { std::cerr << "Usage: avi_smoke output.avi\n"; return 2; }
    const int w = 321, h = 181;
    AviWriter wr;
    if (!wr.open(argv[1], w, h)) { std::cerr << wr.lastError(); return 3; }
    const size_t stride = ((w*3+3)/4)*4;
    std::vector<uint8_t> pixels(stride*h, 0);
    for (int frame=0; frame<45; frame++)
    {
        for (int y=0; y<h; y++) for (int x=0; x<w; x++)
        {
            const size_t i = size_t(y)*stride + x*3;
            pixels[i+0] = uint8_t((x+frame*3)&255);
            pixels[i+1] = uint8_t((y+frame*2)&255);
            pixels[i+2] = uint8_t((x+y)&255);
        }
        if (!wr.writeFrame(pixels.data(), pixels.size()))
        { std::cerr << wr.lastError(); return 4; }
    }
    wr.close();
    if (!wr.lastError().empty()) { std::cerr << wr.lastError(); return 5; }
    std::cout << "OK, 45 frames AVI RGB24 321x181\n";
}
