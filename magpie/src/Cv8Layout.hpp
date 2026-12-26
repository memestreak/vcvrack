// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on CV 8, which is 12 HP. Used like Layout.hpp.
#include "Layout.hpp"

namespace cv8layout {

using standard::Point;
using standard::Rect;
using standard::HEIGHT;

constexpr float WIDTH = 180;

// In em. Capitals are as tall as on VCV Audio 8: 7.45 on its display, and 6.0 in
// "TO DEVICE" for the line under ours.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, STATUS_TEXT = 6.0f / 0.72f;

constexpr float AUDIO_TOP = 18.5f, ROW = 23;
/** One box, with lines between its rows: three with the audio settings, and one with the channels. */
constexpr Rect AUDIO{8, AUDIO_TOP, 164, 4 * ROW};
constexpr Rect DRIVER{8, AUDIO_TOP, 164, ROW}, DEVICE{8, AUDIO_TOP + ROW, 164, ROW};
constexpr Rect RATE{8, AUDIO_TOP + 2 * ROW, 82, ROW}, BLOCK{90, AUDIO_TOP + 2 * ROW, 82, ROW};
constexpr Rect OUT_RANGE{8, AUDIO_TOP + 3 * ROW, 82, ROW}, IN_RANGE{90, AUDIO_TOP + 3 * ROW, 82, ROW};
constexpr Point OUT_LABEL{25, 99}, IN_LABEL{106, 99}; // centers
constexpr float OUT_TEXT = 36, IN_TEXT = 115; // left edges
constexpr Point STATUS{90, 119.5f};

constexpr float TO_HEADING = 135, FROM_HEADING = 240;
constexpr Rect FROM_PLATE{8, 250, 164, 91};
constexpr float COLUMNS[4] = {28, 69.3f, 110.7f, 152};
constexpr float TO_ROWS[2] = {170, 213}, FROM_ROWS[2] = {278.5f, 321.5f};

// Beside each jack, from its center.
constexpr float LABEL_UP = 19;
constexpr float TO_NUMBER = -9, TO_LIGHT = 1, CLIP = 11.5f;
constexpr float FROM_NUMBER = -5, FROM_LIGHT = 5;
constexpr float LIGHT_SIZE = 6, CLIP_WIDTH = 9, CLIP_HEIGHT = 3.5f;

constexpr float LEGEND = 353;

inline Point toJack(int channel) { return {COLUMNS[channel % 4], TO_ROWS[channel / 4]}; }
inline Point fromJack(int channel) { return {COLUMNS[channel % 4], FROM_ROWS[channel / 4]}; }

} // namespace cv8layout
