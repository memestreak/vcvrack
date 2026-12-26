// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Where everything sits on the standard, 8 HP Pad Strip, in Rack pixels
// (15 per HP, 380 tall). The panel art, the widgets and the drawing test all
// read these, so they can't drift apart.

namespace standard {

struct Point { float x, y; };
struct Rect { float x, y, w, h; };

constexpr float WIDTH = 120, HEIGHT = 380;

/** The screws are where they are on VCV's own modules: a square of this size in each
corner, one HP in from the side. Only the title and the logo are between them. */
constexpr float SCREW = 15;
constexpr Point screw(int i, float width) { return {i % 2 ? width - 2 * SCREW : SCREW, i < 2 ? 0 : HEIGHT - SCREW}; }
constexpr float TITLE = 9;
constexpr float LOGO_SIZE = 11;
/** At the bottom, in the middle, as the logo is on VCV's modules. */
constexpr Rect logo(float width) { return {(width - LOGO_SIZE) / 2, HEIGHT - 2 - LOGO_SIZE, LOGO_SIZE, LOGO_SIZE}; }

constexpr Rect NAME{8, 18.5f, 104, 28};
constexpr Rect NOTES{8, NAME.y + NAME.h, 104, 46.5f}; // three lines
/** Both in one box, with a line between them. */
constexpr Rect TEXTS{NAME.x, NAME.y, NAME.w, NAME.h + NOTES.h};
constexpr float NAME_SIZE = 17;
// Capitals 7.5 tall and small letters 5.6, against 7.45 and 5.3 in VCV Notes.
constexpr float NOTES_SIZE = 10.4f;

constexpr float TRIG_HEADING = 100, VELOCITY_HEADING = 196, AUDIO_HEADING = 251;

constexpr Point TRIG_IN{30, 135}, BUTTON{30, 170};
constexpr Rect TRIG_PLATE{56, 107, 56, 79};
constexpr Point TRIG_OUT[4] = {{70.5f, 135}, {97.5f, 135}, {70.5f, 170}, {97.5f, 170}};

constexpr Point VELOCITY_IN{20.5f, 227};
constexpr Rect VELOCITY_PLATE{37, 203, 75, 38};
constexpr Point VELOCITY_OUT[3] = {{50, 227}, {74.5f, 227}, {99, 227}};

constexpr Point AUDIO_IN[2] = {{35, 279}, {85, 279}};
constexpr Rect AUDIO_PLATE{8, 306.5f, 104, 55};
constexpr Point AUDIO_OUT[2] = {{35, 332.5f}, {85, 332.5f}};

/** The lettering above and below the jacks. */
constexpr float TRIG_LABELS = 116, BUTTON_LABEL = 153, VELOCITY_LABELS = 209, AUDIO_IN_LABEL = 263, AUDIO_OUT_LABEL = 315.5f;
constexpr float AUDIO_LABELS[2] = {297.5f, 351};

constexpr float JACK_SIZE = 24, BUTTON_SIZE = 23;

} // namespace standard

/** Around the middle of a mode switch: a badge with its name above, at the left for
DRIFT and at the right for VELOCITY. What the switch is called is below, in line with the
captions beside it. */
namespace modeswitch {

using standard::Point;
using standard::Rect;

constexpr float BADGE_AWAY = 25, BADGE_WIDTH = 16, BADGE_HEIGHT = 10.4f, NAME_UP = 13.5f;
constexpr Point badge(Point middle, bool velocity) { return {middle.x + (velocity ? BADGE_AWAY : -BADGE_AWAY), middle.y}; }
constexpr Point name(Point middle, bool velocity) { return {badge(middle, velocity).x, middle.y - NAME_UP}; }
/** A click here, on the badge or the name, chooses the mode. */
constexpr Rect area(Point middle, bool velocity) { return {middle.x + (velocity ? 12 : -44), middle.y - 18, 32, 25}; }
/** Around VARIATION MODE, whose middle is `caption` down the panel. */
constexpr Rect captionArea(Point middle, float caption) { return {middle.x - 34, caption - 6, 68, 12}; }

} // namespace modeswitch
