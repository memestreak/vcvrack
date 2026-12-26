// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on Drum CV, which is 30 HP. Used like Layout.hpp.
#include "Layout.hpp"

namespace drumcvlayout {

using standard::Point;
using standard::Rect;
using standard::HEIGHT;

constexpr float WIDTH = 450;

// In em, all of them sizes that CV 8 uses.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, HEADING_TEXT = 8, LABEL_TEXT = 7.5f, CAPTION_TEXT = 6.5f;

constexpr float DISPLAY_CAPTIONS = 21.5f;
constexpr Rect MODULE{8, 28, 282, 24}, SOUND{298, 28, 144, 24};

/** The middle of the trigger's column. */
constexpr float TRIGGER_X = 25;

constexpr float PLAY_HEADING = 67;
/** Above the trigger column. */
constexpr Point VELOCITY_IN{TRIGGER_X, 92};
/** The strengths, from the softest. */
constexpr Point strengthButton(int strength) { return {67.4f + 30 * strength, 92}; }
constexpr float STRENGTH_RADIUS = 8;
constexpr Rect VARIATION_MODE{318, 78, 60, 28}, VELOCITY_MODE{382, 78, 60, 28};
constexpr float PLAY_CAPTIONS = 113;

constexpr float SOUND_HEADING = 131;
/** Column 0 is the trigger. The CVs are columns 1 to 10. */
constexpr float columnX(int column) { return column == 0 ? TRIGGER_X : 28 + 39.4f * column; }
constexpr float COLUMN_WIDTH = 39;
constexpr float LABELS = 151, KNOBS = 182, READOUTS = 215;
constexpr float KNOB_RADIUS = 12.5f, RING_RADIUS = 16.5f, RING_WIDTH = 3, RING_DOT_RADIUS = 2.4f;
constexpr float READOUT_WIDTH = 35, READOUT_HEIGHT = 14, LABEL_HEIGHT = 16;
/** The trigger's jack, and one for each CV. */
constexpr float IN_LABELS = 231, IN_JACKS = 250;

/** Behind the CVs' jacks, not the trigger's. */
constexpr Rect OUT_PLATE{47.4f, 293, 394.6f, 68};
/** As wide as the plate below it. */
constexpr Rect NOTE{OUT_PLATE.x, 267.5f, OUT_PLATE.w, 20};
constexpr float NOTE_PAD = 6;

/** The line around the trigger's button and jacks. It ends where the plate does. */
constexpr Rect TRIGGER_BOX{8, 141, 2 * (TRIGGER_X - 8), OUT_PLATE.y + OUT_PLATE.h - 141};
constexpr float TRIGGER_BOX_LINE = 1;

/** The names above the knobs say which jack is which, so the CVs have no labels here. The
trigger's is in line with the heading. */
constexpr float OUT_HEADING = 308, OUT_JACKS = 333, TRIG_OUT_LABEL = OUT_HEADING;

/** A box of this size around a center. */
constexpr Rect around(float x, float y, float w, float h) { return {x - w / 2, y - h / 2, w, h}; }
constexpr Rect labelBox(int column) { return around(columnX(column), LABELS, COLUMN_WIDTH, LABEL_HEIGHT); }
/** The knob, or in column 0 the trigger button. */
constexpr Point knob(int column) { return {columnX(column), KNOBS}; }
constexpr Rect readout(int column) { return around(columnX(column), READOUTS, READOUT_WIDTH, READOUT_HEIGHT); }

} // namespace drumcvlayout
