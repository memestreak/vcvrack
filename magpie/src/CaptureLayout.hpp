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

constexpr float WIDTH = 240;

// In em, all of them sizes that CV 8 uses.
constexpr float DISPLAY_TEXT = 7.45f / 0.72f, HEADING_TEXT = 8, LABEL_TEXT = 7.5f, CAPTION_TEXT = 6.5f;

/** In line with Drum CV's MODULE and SOUND, since the two often sit side by side. So are the jacks. */
constexpr Rect NAME{8, drumcvlayout::MODULE.y, 224, drumcvlayout::MODULE.h};

constexpr Rect FEWER{8, 61, 24, 24}, LAYERS{35, 61, 30, 24}, MORE{68, 61, 24, 24};
constexpr float SETTING_CAPTIONS = 94;
constexpr Point MODE_SWITCH{170, 73};

constexpr float TAKES_HEADING = 110;
constexpr Rect slot(int i) { return {8 + 57.f * (i % 4), i < 4 ? 121.f : 171.f, 53, 46}; }

/** The four keys below the takes, each as wide as the slot above it. */
constexpr Rect key(int i) { return {slot(i).x, 225, slot(i).w, 28}; }
constexpr Rect CAPTURE = key(0), PLAY = key(1), CLEAR = key(2), SAVE = key(3);

/** The jacks are in three pairs of equal width. A plate means outputs, on all our modules, so
AUDIO IN has none. */
constexpr float PAIR_WIDTH = 72, PAIR_GAP = 4;
constexpr float pairX(int i) { return 8 + i * (PAIR_WIDTH + PAIR_GAP); }
constexpr float pairMiddle(int i) { return pairX(i) + PAIR_WIDTH / 2; }
constexpr Rect plate(int i) { return {pairX(i), drumcvlayout::OUT_PLATE.y, PAIR_WIDTH, drumcvlayout::OUT_PLATE.h}; }
constexpr Rect AUDIO_OUT_PLATE = plate(0), TO_DRUM_PLATE = plate(1);
constexpr float AUDIO_OUT_MIDDLE = pairMiddle(0), TO_DRUM_MIDDLE = pairMiddle(1), AUDIO_IN_MIDDLE = pairMiddle(2);
constexpr float GROUP_CAPTIONS = drumcvlayout::OUT_HEADING, JACKS = drumcvlayout::OUT_JACKS, JACK_LABELS = drumcvlayout::OUT_LABELS;
/** From the middle of a pair to each of its jacks. */
constexpr float JACK_AWAY = 17;
constexpr float OUT_LEFT = AUDIO_OUT_MIDDLE - JACK_AWAY, OUT_RIGHT = AUDIO_OUT_MIDDLE + JACK_AWAY;
constexpr float TRIG = TO_DRUM_MIDDLE - JACK_AWAY, VELOCITY = TO_DRUM_MIDDLE + JACK_AWAY;
constexpr float IN_LEFT = AUDIO_IN_MIDDLE - JACK_AWAY, IN_RIGHT = AUDIO_IN_MIDDLE + JACK_AWAY;

/** Halfway between the keys and the plates, with its label beside it. */
constexpr Point TRIG_IN{OUT_LEFT, (CAPTURE.y + CAPTURE.h + AUDIO_OUT_PLATE.y) / 2};
constexpr float TRIG_IN_LABEL = TRIG_IN.x + 17;

} // namespace capturelayout
