// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on ADAT CV 8, which is 12 HP. Used like Layout.hpp.
#include "Layout.hpp"

namespace adatlayout {

using standard::Point;
using standard::Rect;
using standard::HEIGHT;
using standard::LOGO;

constexpr float WIDTH = 180;

// In em. Capitals are as tall as on VCV Audio 8: 7.45 on its display, and 6.0 in
// "TO DEVICE" for the line under ours.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, STATUS_TEXT = 6.0f / 0.72f;

constexpr float ROW = 22; // of the audio settings
constexpr Rect AUDIO{8, 23, 164, 3 * ROW};
constexpr Rect DRIVER{8, 23, 164, ROW}, DEVICE{8, 23 + ROW, 164, ROW};
constexpr Rect RATE{8, 23 + 2 * ROW, 82, ROW}, BLOCK{90, 23 + 2 * ROW, 82, ROW};
constexpr Rect RANGES{8, 93, 164, 23};
constexpr Rect OUT_RANGE{8, 93, 86, 23}, IN_RANGE{94, 93, 78, 23};
constexpr Point OUT_LABEL{25, 104.5f}, IN_LABEL{106, 104.5f}; // centers
constexpr float OUT_TEXT = 36, IN_TEXT = 115; // left edges
constexpr Point STATUS{90, 126};

constexpr float TO_HEADING = 143, FROM_HEADING = 250;
constexpr Rect FROM_PLATE{8, 260, 164, 94};
constexpr float COLUMNS[4] = {28, 69.3f, 110.7f, 152};
constexpr float TO_ROWS[2] = {179, 223}, FROM_ROWS[2] = {289, 333};

// Beside each jack, from its center.
constexpr float LABEL_UP = 19;
constexpr float TO_NUMBER = -9, TO_LIGHT = 1, CLIP = 11.5f;
constexpr float FROM_NUMBER = -5, FROM_LIGHT = 5;
constexpr float LIGHT_SIZE = 6, CLIP_WIDTH = 9, CLIP_HEIGHT = 3.5f;

constexpr float LEGEND = 368;

inline Point toJack(int channel) { return {COLUMNS[channel % 4], TO_ROWS[channel / 4]}; }
inline Point fromJack(int channel) { return {COLUMNS[channel % 4], FROM_ROWS[channel / 4]}; }

} // namespace adatlayout
