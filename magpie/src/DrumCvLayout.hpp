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
/** Above the trigger column. */
constexpr Point VELOCITY_IN{28, 102};
/** The strengths, from the softest. */
constexpr Point strengthButton(int strength) { return {67.4f + 30 * strength, 102}; }
constexpr float STRENGTH_RADIUS = 8;
constexpr Rect VARIATION_MODE{318, 88, 60, 28}, VELOCITY_MODE{382, 88, 60, 28};
constexpr float PLAY_CAPTIONS = 123;

constexpr float SOUND_HEADING = 142;
/** Column 0 is the trigger. The CVs are columns 1 to 10. */
constexpr float columnX(int column) { return 28 + 39.4f * column; }
constexpr float COLUMN_WIDTH = 39;
constexpr float LABELS = 162, KNOBS = 193, READOUTS = 226;
constexpr float KNOB_RADIUS = 12.5f, RING_RADIUS = 16.5f, RING_WIDTH = 3, RING_DOT_RADIUS = 2.4f;
constexpr float READOUT_WIDTH = 35, READOUT_HEIGHT = 14, LABEL_HEIGHT = 16;
/** The trigger's jack, and one for each CV. */
constexpr float IN_LABELS = 242, IN_JACKS = 261;

/** Behind the CVs' jacks, not the trigger's. */
constexpr Rect OUT_PLATE{47.4f, 304, 394.6f, 68};
/** As wide as the plate below it. */
constexpr Rect NOTE{OUT_PLATE.x, 278.5f, OUT_PLATE.w, 20};
constexpr float NOTE_PAD = 6;

/** The CVs' numbers are below their jacks. The trigger's label is above, as TRIG IN's is. */
constexpr float OUT_HEADING = 314, OUT_JACKS = 336, OUT_LABELS = 357, TRIG_OUT_LABEL = OUT_JACKS - (IN_JACKS - IN_LABELS);

/** A box of this size around a center. */
constexpr Rect around(float x, float y, float w, float h) { return {x - w / 2, y - h / 2, w, h}; }
constexpr Rect labelBox(int column) { return around(columnX(column), LABELS, COLUMN_WIDTH, LABEL_HEIGHT); }
/** The knob, or in column 0 the trigger button. */
constexpr Point knob(int column) { return {columnX(column), KNOBS}; }
constexpr Rect readout(int column) { return around(columnX(column), READOUTS, READOUT_WIDTH, READOUT_HEIGHT); }

} // namespace drumcvlayout
