// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "WinxCapture.h"
#include <cstdlib>

int main(int argc, char** argv)
{
    using namespace melonDS;
    if (argc != 2) return 1;
    const unsigned expected = std::strtoul(argv[1], nullptr, 10);
    if ((1u << WinxCapture::PowerShift()) != expected) return 2;
    if (WinxCapture::PowerShift(0) != WinxCapture::PowerShift()) return 3;
    if (WinxCapture::PowerShift(1) != 0) return 4; // DSi clock switching.
    return 0;
}
