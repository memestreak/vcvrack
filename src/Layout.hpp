#pragma once
// Where everything sits on the standard, 8 HP Pad Strip, in Rack pixels
// (15 per HP, 380 tall). The panel art, the widgets and the drawing test all
// read these, so they can't drift apart.

namespace standard {

struct Point { float x, y; };
struct Rect { float x, y, w, h; };

constexpr float WIDTH = 120, HEIGHT = 380;

constexpr Rect LOGO{8, 5, 13, 13};
constexpr Rect NAME{8, 24, 104, 30};
constexpr Rect NOTES{8, 58, 104, 80};
constexpr float NAME_SIZE = 17;
// Capitals 7.5 tall and small letters 5.6, against 7.45 and 5.3 in VCV Notes.
constexpr float NOTES_SIZE = 10.4f;

constexpr Point TRIG_IN{30, 189}, BUTTON{30, 225};
constexpr Rect TRIG_PLATE{56, 160, 56, 81};
constexpr Point TRIG_OUT[4] = {{70.5f, 189}, {97.5f, 189}, {70.5f, 225}, {97.5f, 225}};

constexpr Point AUDIO_IN[2] = {{35, 286}, {85, 286}};
constexpr Rect AUDIO_PLATE{8, 313, 104, 54};
constexpr Point AUDIO_OUT[2] = {{35, 339}, {85, 339}};

constexpr float JACK_SIZE = 24, BUTTON_SIZE = 23;

} // namespace standard
