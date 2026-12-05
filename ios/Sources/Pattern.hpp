// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

namespace flatheadset {
// Writes full-panel RGBA8, left eye first. Coordinates and circles use pixels.
// Rejects invalid dimensions/stride/capacity without writing any bytes.
bool makePattern(std::uint32_t width, std::uint32_t height,
                 std::uint8_t* rgba, std::size_t stride, std::size_t capacity);
// The fit's test picture (row 1079), drawn in place of the desktop while the hidden Catch setting "testPicture" is
// on: the same grid, edges and L and R marks, with concentric circles every tenth of the eye's shorter side out to
// its corners, at the same place in both eyes, so the curve and the picture's size can be read through the lenses.
bool makeTestPicture(std::uint32_t width, std::uint32_t height,
                     std::uint8_t* rgba, std::size_t stride, std::size_t capacity);
}
