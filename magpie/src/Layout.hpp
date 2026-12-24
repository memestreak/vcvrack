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

// Text sizes in em, for every module. Each gives capitals as tall as VCV's own
// modules have: 9.0 for the title, 6.0 for headings and controls ("TO DEVICE" on
// Audio 8), 4.8 for jacks, and 7.45 on displays.
constexpr float TITLE_TEXT = 9.0f / 0.70f; // Space Grotesk, the rest are Manrope
constexpr float HEADING_TEXT = 6.0f / 0.72f, JACK_TEXT = 4.8f / 0.72f, DISPLAY_TEXT = 7.45f / 0.72f;

constexpr Rect LOGO{8, 5, 13, 13};
constexpr Rect NAME{8, 23, 104, 28};
constexpr Rect NOTES{8, 53.5f, 104, 44}; // three lines
constexpr float NAME_SIZE = 17;
// Capitals 7.5 tall and small letters 5.6, against 7.45 and 5.3 in VCV Notes.
constexpr float NOTES_SIZE = 10.4f;

constexpr float TRIG_HEADING = 105, VELOCITY_HEADING = 204, AUDIO_HEADING = 260;

constexpr Point TRIG_IN{30, 141}, BUTTON{30, 177};
constexpr Rect TRIG_PLATE{56, 112, 56, 81};
constexpr Point TRIG_OUT[4] = {{70.5f, 141}, {97.5f, 141}, {70.5f, 177}, {97.5f, 177}};

constexpr Point VELOCITY_IN{20.5f, 235};
constexpr Rect VELOCITY_PLATE{37, 211, 75, 38};
constexpr Point VELOCITY_OUT[3] = {{50, 235}, {74.5f, 235}, {99, 235}};

constexpr Point AUDIO_IN[2] = {{35, 289}, {85, 289}};
constexpr Rect AUDIO_PLATE{8, 317, 104, 55};
constexpr Point AUDIO_OUT[2] = {{35, 343}, {85, 343}};

constexpr float JACK_SIZE = 24, BUTTON_SIZE = 23;

} // namespace standard
