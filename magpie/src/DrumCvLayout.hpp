// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on Drum CV, which is 30 HP. Used like Layout.hpp.
#include "Layout.hpp"

namespace drumcvlayout {

using standard::Point;
using standard::Rect;
using standard::HEIGHT;
using standard::LOGO;

constexpr float WIDTH = 450;

// In em, all of them sizes that CV 8 uses.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, HEADING_TEXT = 8, LABEL_TEXT = 7.5f, CAPTION_TEXT = 6.5f;

constexpr float DISPLAY_CAPTIONS = 27;
constexpr Rect MODULE{8, 34, 282, 24}, SOUND{298, 34, 144, 24};

constexpr float PLAY_HEADING = 76;
/** The strengths, from the hardest. */
constexpr Point strengthButton(int strength) { return {20 + 25.f * strength, 102}; }
constexpr float STRENGTH_RADIUS = 8;
constexpr Point VELOCITY_LABEL{240, 102}, VELOCITY_IN{283, 102};
constexpr Rect VARIATION_MODE{318, 88, 60, 28}, VELOCITY_MODE{382, 88, 60, 28};
constexpr float PLAY_CAPTIONS = 123;

constexpr float SOUND_HEADING = 142;
/** Column 0 is the trigger. The CVs are columns 1 to 10. */
constexpr float columnX(int column) { return 28 + 39.4f * column; }
constexpr float COLUMN_WIDTH = 39;
constexpr float LABELS = 162, KNOBS = 193, READOUTS = 226;
constexpr float KNOB_RADIUS = 13, RING_RADIUS = 17.4f, RING_WIDTH = 3;
constexpr float READOUT_WIDTH = 35, READOUT_HEIGHT = 14, LABEL_HEIGHT = 16;
constexpr float TRIG_BUTTON = 186.5f, TRIG_READOUT = 209, TRIG_IN_LABEL = 223, TRIG_IN = 241;

constexpr Rect NOTE{55, 253, 387, 20};
constexpr float NOTE_CAPTION = 61, NOTE_TEXT = 113; // left edges

constexpr Rect OUT_PLATE{8, 282, 434, 90};
constexpr float OUT_HEADING = 291, OUT_JACKS = 322, OUT_LABELS = 303;

/** A box of this size around a center. */
constexpr Rect around(float x, float y, float w, float h) { return {x - w / 2, y - h / 2, w, h}; }
constexpr Rect labelBox(int column) { return around(columnX(column), LABELS, COLUMN_WIDTH, LABEL_HEIGHT); }
/** The knob, or in column 0 the trigger button, which has a ring as well. */
constexpr Point knob(int column) { return {columnX(column), column ? KNOBS : TRIG_BUTTON}; }
constexpr Rect readout(int column) {
	return around(columnX(column), column ? READOUTS : TRIG_READOUT, READOUT_WIDTH, READOUT_HEIGHT);
}
constexpr Rect NOTE_BOX{NOTE_TEXT, NOTE.y, NOTE.x + NOTE.w - NOTE_TEXT, NOTE.h};

} // namespace drumcvlayout
