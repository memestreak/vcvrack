// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DrumCvScreen.hpp"
#include "DrumCvLayout.hpp"

using namespace drumcvlayout;
using drumcv::COLUMNS;
using drumcv::Range;
using drumcv::STRENGTHS;

namespace {

// NanoVG sizes a font by its full height, which in Manrope is 1.366 em.
constexpr float EM = 1.366f;
constexpr float PAD = 6;
// Knobs turn from seven o'clock to five o'clock. NanoVG's angles start at three.
constexpr float KNOB_START = 0.75f * M_PI, KNOB_SWEEP = 1.5f * M_PI;

const NVGcolor INK = nvgRGB(0xe8, 0xe8, 0xe7), QUIET = nvgRGB(0xbb, 0xb8, 0xb6), ORANGE = nvgRGB(0xf0, 0x8a, 0x3c), LAVENDER = nvgRGB(0xb6, 0x9c, 0xf0);
const NVGcolor PANEL = nvgRGB(0x23, 0x20, 0x1e), PLATE = nvgRGB(0x40, 0x3c, 0x38), DARK = nvgRGB(0x09, 0x08, 0x07);

void text(NVGcontext* vg, const std::string& s, float x, float y, float size, int align, NVGcolor color) {
	nvgFontSize(vg, size * EM);
	nvgTextLetterSpacing(vg, 0);
	nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, color);
	nvgText(vg, x, y, s.c_str(), NULL);
}

void box(NVGcontext* vg, Rect r, NVGcolor color) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, r.x, r.y, r.w, r.h, 3);
	nvgFillColor(vg, color);
	nvgFill(vg);
}

Point center(Rect r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

float angleAt(float position) { return KNOB_START + KNOB_SWEEP * position; }

/** Part of a ring, between two places in the range from 0 to 1. */
void arc(NVGcontext* vg, Point c, float from, float to, NVGcolor color) {
	nvgBeginPath(vg);
	nvgArc(vg, c.x, c.y, RING_RADIUS, angleAt(std::min(from, to)), angleAt(std::max(from, to)), NVG_CW);
	nvgStrokeWidth(vg, RING_WIDTH);
	nvgStrokeColor(vg, color);
	nvgStroke(vg);
}

void dot(NVGcontext* vg, float x, float y, float radius, NVGcolor color) {
	nvgBeginPath(vg);
	nvgCircle(vg, x, y, radius);
	nvgFillColor(vg, color);
	nvgFill(vg);
}

/** From the knob's voltage to where the hardest hit lands, with a dot there. */
void drawVelocityRing(NVGcontext* vg, Point c, const Range& range, float volts, float amount) {
	float end = range.position(volts + amount);
	if (amount != 0) arc(vg, c, range.position(volts), end, LAVENDER);
	dot(vg, c.x + RING_RADIUS * std::cos(angleAt(end)), c.y + RING_RADIUS * std::sin(angleAt(end)), RING_DOT_RADIUS, LAVENDER);
}

/** As far as hits can vary, to both sides of the knob's voltage. */
void drawVariationRing(NVGcontext* vg, Point c, const Range& range, float volts, float amount) {
	if (amount > 0) arc(vg, c, range.position(volts - amount), range.position(volts + amount), ORANGE);
}

void drawKnob(NVGcontext* vg, Point c, float position) {
	dot(vg, c.x, c.y, KNOB_RADIUS, nvgRGB(0x5b, 0x55, 0x50));
	rack::math::Vec direction(std::cos(angleAt(position)), std::sin(angleAt(position)));
	nvgBeginPath(vg);
	nvgMoveTo(vg, c.x + 5 * direction.x, c.y + 5 * direction.y);
	nvgLineTo(vg, c.x + 11 * direction.x, c.y + 11 * direction.y);
	nvgLineCap(vg, NVG_ROUND);
	nvgStrokeWidth(vg, 2);
	nvgStrokeColor(vg, INK);
	nvgStroke(vg);
	nvgLineCap(vg, NVG_BUTT);
}

/** `format` is for printf, with the sign it should have. */
std::string voltsText(const char* format, float volts) {
	if (std::fabs(volts) < 0.005f) volts = 0; // never -0.00
	return rack::string::f(format, volts);
}

/** A name, or what to do when there is none, and an arrow for the menu. */
void drawDisplay(NVGcontext* vg, Rect r, const std::string& name, const char* otherwise) {
	float y = r.y + r.h / 2, right = r.x + r.w - PAD;
	nvgSave(vg);
	nvgIntersectScissor(vg, r.x, r.y, r.w - 3 * PAD, r.h);
	text(vg, name.empty() ? otherwise : name, r.x + PAD, y, DISPLAY_TEXT, NVG_ALIGN_LEFT, name.empty() ? QUIET : INK);
	nvgRestore(vg);
	nvgBeginPath(vg);
	nvgMoveTo(vg, right - 7, y - 2);
	nvgLineTo(vg, right, y - 2);
	nvgLineTo(vg, right - 3.5f, y + 2.5f);
	nvgClosePath(vg);
	nvgFillColor(vg, QUIET);
	nvgFill(vg);
}

} // namespace

void DrumCvScreen::drawBody(NVGcontext* vg) const {
	nvgSave(vg);
	for (int i = 0; i < STRENGTHS; i++) dot(vg, strengthButton(i).x, strengthButton(i).y, STRENGTH_RADIUS, PLATE);
	box(vg, RESET, PLATE);
	box(vg, VARIATION_MODE, PLATE);
	box(vg, VELOCITY_MODE, PLATE);
	arc(vg, knob(0), 0, 1, DARK);
	if (velocityMode) drawVelocityRing(vg, knob(0), drumcv::TRIGGER_RANGE, settings.trigger, settings.triggerVelocity);
	for (int c = 0; c < COLUMNS; c++) {
		const Range& range = columns[c].range;
		Point center = knob(c + 1);
		arc(vg, center, 0, 1, DARK);
		if (velocityMode) drawVelocityRing(vg, center, range, settings.volts[c], settings.velocity[c]);
		else drawVariationRing(vg, center, range, settings.volts[c], settings.variation[c]);
		drawKnob(vg, center, range.position(settings.volts[c]));
	}
	nvgRestore(vg);
}

void DrumCvScreen::drawShade(NVGcontext* vg) const {
	auto shade = [&](Rect r, NVGcolor color) {
		nvgBeginPath(vg);
		nvgRect(vg, r.x, r.y, r.w, r.h);
		nvgFillColor(vg, nvgTransRGBAf(color, 1 - FAINT));
		nvgFill(vg);
	};
	for (int c = 0; c < COLUMNS; c++) {
		if (columns[c].used) continue;
		shade(around(columnX(c + 1), KNOBS, COLUMN_WIDTH, COLUMN_WIDTH), PANEL);
		float top = OUT_LABELS - 5;
		shade(around(columnX(c + 1), (top + OUT_JACKS + 13) / 2, 26, OUT_JACKS + 13 - top), PLATE);
	}
	// The buttons and the velocity jack, with their captions.
	if (!velocityMode) shade({8, 86, RESET.x - 4 - 8, PLAY_CAPTIONS + 5 - 86}, PANEL);
}

std::string DrumCvScreen::readoutText(int column) const {
	bool isTrigger = column == 0;
	if (column != ringInUse) return voltsText("%.2f V", isTrigger ? settings.trigger : settings.volts[column - 1]);
	if (velocityMode) return voltsText("%+.2f V", isTrigger ? settings.triggerVelocity : settings.velocity[column - 1]);
	return voltsText("±%.2f V", settings.variation[column - 1]);
}

void DrumCvScreen::drawLit(NVGcontext* vg, int medium, int bold) const {
	const NVGcolor amount = velocityMode ? LAVENDER : ORANGE;
	nvgSave(vg);
	nvgFontFaceId(vg, medium);
	drawDisplay(vg, MODULE, module, "Choose a module");
	drawDisplay(vg, SOUND, sound, "Choose a sound");
	for (int c = 0; c <= COLUMNS; c++) {
		bool used = c == 0 || columns[c - 1].used;
		Point p = center(readout(c));
		text(vg, readoutText(c), p.x, p.y, LABEL_TEXT, NVG_ALIGN_CENTER, nvgTransRGBAf(c == ringInUse ? amount : INK, used ? 1 : FAINT));
	}

	nvgFontFaceId(vg, bold);
	for (int i = 0; i < STRENGTHS; i++) {
		Point p = strengthButton(i);
		if (velocityMode) dot(vg, p.x, p.y, STRENGTH_RADIUS, nvgLerpRGBA(LAVENDER, nvgRGB(0xff, 0xff, 0xff), pressed[i]));
		text(vg, rack::string::f("%d", i + 1), p.x, p.y, HEADING_TEXT, NVG_ALIGN_CENTER, velocityMode ? DARK : nvgTransRGBAf(INK, FAINT));
	}
	auto key = [&](Rect r, const char* name, bool lit, NVGcolor light) {
		if (lit) box(vg, r, light);
		text(vg, name, center(r).x, center(r).y, LABEL_TEXT, NVG_ALIGN_CENTER, lit ? DARK : INK);
	};
	key(RESET, "RESET", false, ORANGE);
	key(VARIATION_MODE, "VARIATION", !velocityMode, ORANGE);
	key(VELOCITY_MODE, "VELOCITY", velocityMode, LAVENDER);
	nvgRestore(vg);
}
