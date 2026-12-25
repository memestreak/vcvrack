// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on Capture, which is 16 HP. Used like Layout.hpp.
#include "DrumCvLayout.hpp"
#include "Layout.hpp"

namespace capturelayout {

using standard::Point;
using standard::Rect;
using standard::HEIGHT;
using standard::LOGO;

constexpr float WIDTH = 240;

// In em, all of them sizes that CV 8 uses.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, STATUS_TEXT = 6.f / 0.72f, HEADING_TEXT = 8, LABEL_TEXT = 7.5f, CAPTION_TEXT = 6.5f;

constexpr Rect NAME{8, 23, 224, 24};

constexpr Rect FEWER{8, 55, 24, 24}, LAYERS{35, 55, 30, 24}, MORE{68, 55, 24, 24};
constexpr Rect VARIATION_MODE{106, 55, 61, 24}, VELOCITY_MODE{171, 55, 61, 24};
constexpr float SETTING_CAPTIONS = 88;

constexpr float TAKES_HEADING = 103;
constexpr Rect slot(int i) { return {8 + 57.f * (i % 4), i < 4 ? 114.f : 164.f, 53, 46}; }

constexpr Rect STATUS{8, 216, 224, 18};
constexpr Rect CAPTURE{8, 238, 62, 28}, PLAY{74, 238, 50, 28}, CLEAR{128, 238, 50, 28}, SAVE{182, 238, 50, 28};

/** The jacks are in line with Drum CV's CV OUT, since the two often sit side by side. */
constexpr Rect PLATE{8, drumcvlayout::OUT_PLATE.y, 224, drumcvlayout::OUT_PLATE.h};
constexpr float GROUP_CAPTIONS = drumcvlayout::OUT_HEADING, JACKS = drumcvlayout::OUT_JACKS, JACK_LABELS = drumcvlayout::OUT_LABELS;
constexpr float OUT_LEFT = 32, OUT_RIGHT = 66, TRIG = 102, VELOCITY = 138, IN_LEFT = 174, IN_RIGHT = 208;

/** Halfway between the keys and the plate, with its label beside it. */
constexpr Point TRIG_IN{OUT_LEFT, (CAPTURE.y + CAPTURE.h + PLATE.y) / 2};
constexpr float TRIG_IN_LABEL = 49;

} // namespace capturelayout
