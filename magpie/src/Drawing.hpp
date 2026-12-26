// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// What the screens of Drum CV and Capture draw with.
#include <nanovg.h>
#include <string>
#include "Layout.hpp"

namespace drawing {

// NanoVG sizes a font by its full height, which in Manrope is 1.366 em.
constexpr float EM = 1.366f;
/** Times a size meant for Manrope, this makes Space Mono's capitals as tall. */
constexpr float MONO_SCALE = (1.481f / 1.366f) * (0.72f / 0.70f);

/** NanoVG's handles of the fonts, or -1. */
struct Fonts {
	int medium, bold; // Manrope
	int mono; // Space Mono
};

const NVGcolor INK = nvgRGB(0xe8, 0xe8, 0xe7), QUIET = nvgRGB(0xbb, 0xb8, 0xb6), ORANGE = nvgRGB(0xf0, 0x8a, 0x3c), LAVENDER = nvgRGB(0xb6, 0x9c, 0xf0), BLUE = nvgRGB(0x7f, 0xb0, 0xe6);
// The two modes of Drum CV and Capture, wherever they show.
const NVGcolor VELOCITY_COLOR = ORANGE, DRIFT_COLOR = LAVENDER;
// Magpie's own Play and Stop symbols.
const NVGcolor GREEN = nvgRGB(0x4c, 0xc4, 0x7a), RED = nvgRGB(0xe8, 0x68, 0x6c);
const NVGcolor PANEL = nvgRGB(0x23, 0x20, 0x1e), PLATE = nvgRGB(0x40, 0x3c, 0x38), DARK = nvgRGB(0x09, 0x08, 0x07);

inline standard::Point center(standard::Rect r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

/** One line, `size` em tall, in the font already chosen on `vg`. */
inline void text(NVGcontext* vg, const std::string& s, float x, float y, float size, int align, NVGcolor color) {
	nvgFontSize(vg, size * EM);
	nvgTextLetterSpacing(vg, 0);
	nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, color);
	nvgText(vg, x, y, s.c_str(), NULL);
}

inline void box(NVGcontext* vg, standard::Rect r, NVGcolor color, float radius = 3) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, r.x, r.y, r.w, r.h, radius);
	nvgFillColor(vg, color);
	nvgFill(vg);
}

inline void dot(NVGcontext* vg, float x, float y, float radius, NVGcolor color) {
	nvgBeginPath(vg);
	nvgCircle(vg, x, y, radius);
	nvgFillColor(vg, color);
	nvgFill(vg);
}

/** How far a round button's face reaches, inside its dark border. */
constexpr float buttonFace(float radius) { return radius * 0.82f; }

/** A round push button, with a dark border like VCV's own. */
inline void roundButton(NVGcontext* vg, float x, float y, float radius, NVGcolor color) {
	dot(vg, x, y, radius, nvgRGB(0, 0, 0));
	dot(vg, x, y, buttonFace(radius), color);
}

/** Beside a mode switch: a ramp and VELOCITY, or a wandering line and DRIFT. */
inline void modeName(NVGcontext* vg, const Fonts& fonts, standard::Point middle, bool velocity, bool chosen) {
	const NVGcolor color = velocity ? VELOCITY_COLOR : DRIFT_COLOR;
	const standard::Point badge = modeswitch::badge(middle, velocity);
	box(vg, {badge.x - modeswitch::BADGE_WIDTH / 2, badge.y - modeswitch::BADGE_HEIGHT / 2, modeswitch::BADGE_WIDTH, modeswitch::BADGE_HEIGHT}, chosen ? color : PLATE, 2.4f);
	const NVGcolor mark = chosen ? DARK : QUIET;
	nvgSave(vg);
	nvgTranslate(vg, badge.x, badge.y);
	nvgBeginPath(vg);
	if (velocity) {
		nvgMoveTo(vg, -5, 3);
		nvgLineTo(vg, 5, -3);
		nvgLineTo(vg, 5, 3);
		nvgClosePath(vg);
		nvgFillColor(vg, mark);
		nvgFill(vg);
	}
	else {
		nvgMoveTo(vg, -5, 1);
		nvgBezierTo(vg, -4, -4, -2.8f, -3.5f, -2, 0);
		nvgBezierTo(vg, -1.2f, 3.5f, -0.4f, 3.6f, 0.6f, 0.4f);
		nvgBezierTo(vg, 1.6f, -2.8f, 2.2f, -4.6f, 3.2f, -1);
		nvgBezierTo(vg, 4.2f, 2.6f, 4.4f, 1.6f, 5, 0.4f);
		nvgLineCap(vg, NVG_ROUND);
		nvgStrokeWidth(vg, 1.3f);
		nvgStrokeColor(vg, mark);
		nvgStroke(vg);
	}
	nvgRestore(vg);
	nvgFontFaceId(vg, fonts.bold);
	text(vg, velocity ? "VELOCITY" : "DRIFT", modeswitch::name(middle, velocity).x, modeswitch::name(middle, velocity).y, 7.5f, NVG_ALIGN_CENTER, chosen ? color : nvgRGB(0x8a, 0x84, 0x7f));
}
inline void modeNames(NVGcontext* vg, const Fonts& fonts, standard::Point middle, bool velocityMode) {
	for (bool velocity : {false, true}) modeName(vg, fonts, middle, velocity, velocity == velocityMode);
}

} // namespace drawing
