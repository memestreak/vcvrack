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
/** One box for all the texts: the two names side by side, and the notes in a row below them. */
constexpr Rect TEXTS{8, 28, 434, 48};
constexpr Rect MODULE{TEXTS.x, TEXTS.y, 286, 24}, SOUND{MODULE.x + MODULE.w, TEXTS.y, TEXTS.w - MODULE.w, MODULE.h};
constexpr Rect NOTE{TEXTS.x, MODULE.y + MODULE.h, TEXTS.w, TEXTS.h - MODULE.h};
constexpr float NOTE_PAD = 6;

/** The middle of the trigger's column. */
constexpr float TRIGGER_X = 25;

constexpr float PLAY_HEADING = 91;
/** Above the trigger column. */
constexpr Point VELOCITY_IN{TRIGGER_X, 117};
constexpr Point MODE_SWITCH{380, 117};
/** The touch strip, from the softest hit at the left to the hardest at the right. */
constexpr float STRENGTH_STRIP_WIDTH = 243.2f, STRENGTH_STRIP_HEIGHT = 18.6f;
/** Halfway between the VELOCITY jack and DRIFT's badge. */
constexpr float STRENGTH_STRIP_X = (VELOCITY_IN.x + standard::JACK_SIZE / 2 + modeswitch::badge(MODE_SWITCH, false).x - modeswitch::BADGE_WIDTH / 2) / 2;
constexpr Rect STRENGTH_STRIP{STRENGTH_STRIP_X - STRENGTH_STRIP_WIDTH / 2, VELOCITY_IN.y - STRENGTH_STRIP_HEIGHT / 2, STRENGTH_STRIP_WIDTH, STRENGTH_STRIP_HEIGHT};
/** This close to an end of the strip, a hit is the softest or the hardest. */
constexpr float STRENGTH_STRIP_END = 4;
/** The strength of a hit at this place on the strip, from 0 to 1. */
constexpr float strengthAt(float x) {
	const float strength = (x - STRENGTH_STRIP.x - STRENGTH_STRIP_END) / (STRENGTH_STRIP.w - 2 * STRENGTH_STRIP_END);
	return strength < 0 ? 0 : strength > 1 ? 1 : strength;
}
constexpr float PLAY_CAPTIONS = 138;

constexpr float SOUND_HEADING = 158;
/** Column 0 is the trigger. The CVs are columns 1 to 10. */
constexpr float columnX(int column) { return column == 0 ? TRIGGER_X : 28 + 39.4f * column; }
constexpr float COLUMN_WIDTH = 39;
/** From top to bottom: a CV's number, its knob, its name and its CV input. In column 0, the trigger's button, TRIG and its input. */
constexpr float KNOB_NUMBERS = 177, KNOBS = 203, LABELS = 234, IN_JACKS = 262;
constexpr float KNOB_RADIUS = 12.5f, RING_RADIUS = 16.5f, RING_WIDTH = 3, RING_DOT_RADIUS = 2.4f;
constexpr float LABEL_HEIGHT = 16;
/** A thin line joins each knob to its jack, with a gap this far above and below the middle of the name. */
constexpr float JOIN_WIDTH = 1, JOIN_GAP = 5.7f;

/** Behind the CVs' outputs. The trigger's has a plate of its own, TRIGGER_OUT_PLATE. */
constexpr Rect OUT_PLATE{47.4f, 293, 394.6f, 68};

/** The line around the trigger's button and jacks. It ends where the plate does. */
constexpr Rect TRIGGER_BOX{8, 168, 2 * (TRIGGER_X - 8), OUT_PLATE.y + OUT_PLATE.h - 168};
constexpr float TRIGGER_BOX_LINE = 1;
/** Fills the bottom of the box, inside its line, from level with the top of the CVs' plate. */
constexpr Rect TRIGGER_OUT_PLATE{TRIGGER_BOX.x + TRIGGER_BOX_LINE, OUT_PLATE.y, TRIGGER_BOX.w - 2 * TRIGGER_BOX_LINE, OUT_PLATE.h - TRIGGER_BOX_LINE};

/** The CVs' numbers are here again, below their jacks. The trigger's label is above, in line with the heading. */
constexpr float OUT_HEADING = 303, OUT_JACKS = 325, OUT_LABELS = 346, TRIG_OUT_LABEL = OUT_HEADING;

/** A box of this size around a center. */
constexpr Rect around(float x, float y, float w, float h) { return {x - w / 2, y - h / 2, w, h}; }
constexpr Rect labelBox(int column) { return around(columnX(column), LABELS, COLUMN_WIDTH, LABEL_HEIGHT); }
/** The knob, or in column 0 the trigger button. */
constexpr Point knob(int column) { return {columnX(column), KNOBS}; }

} // namespace drumcvlayout
