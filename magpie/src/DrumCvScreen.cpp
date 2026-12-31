// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DrumCvScreen.hpp"
#include "Drawing.hpp"
#include "DrumCvLayout.hpp"

using namespace drawing;
using namespace drumcvlayout;
using drumcv::COLUMNS;
using drumcv::Range;

namespace {

constexpr float PAD = 6;
// Knobs turn from seven o'clock to five o'clock. NanoVG's angles start at three.
constexpr float KNOB_START = 0.75f * M_PI, KNOB_SWEEP = 1.5f * M_PI;

float angleAt(float position) { return KNOB_START + KNOB_SWEEP * position; }

/** Part of a ring, between two places in the range from 0 to 1. */
void arc(NVGcontext* vg, Point c, float from, float to, NVGcolor color) {
	nvgBeginPath(vg);
	nvgArc(vg, c.x, c.y, RING_RADIUS, angleAt(std::min(from, to)), angleAt(std::max(from, to)), NVG_CW);
	nvgStrokeWidth(vg, RING_WIDTH);
	nvgStrokeColor(vg, color);
	nvgStroke(vg);
}

void ringDot(NVGcontext* vg, Point c, float position, NVGcolor color) {
	dot(vg, c.x + RING_RADIUS * std::cos(angleAt(position)), c.y + RING_RADIUS * std::sin(angleAt(position)), RING_DOT_RADIUS, color);
}

/** From the knob's voltage to where the hardest hit lands, with a dot there. */
void drawVelocityRing(NVGcontext* vg, Point c, const Range& range, float volts, float amount) {
	float end = range.position(volts + amount);
	if (amount != 0) arc(vg, c, range.position(volts), end, VELOCITY_COLOR);
	ringDot(vg, c, end, VELOCITY_COLOR);
}

/** As far as hits can vary, to both sides of the knob's voltage. */
void drawVariationRing(NVGcontext* vg, Point c, const Range& range, float volts, float amount) {
	if (amount > 0) arc(vg, c, range.position(volts - amount), range.position(volts + amount), DRIFT_COLOR);
}

/** From zero at the top to a CV input's amount, with a dot there. */
void drawCvRing(NVGcontext* vg, Point c, float amount) {
	float end = 0.5f + amount / 2;
	if (amount != 0) arc(vg, c, 0.5f, end, BLUE);
	ringDot(vg, c, end, BLUE);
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

/** A name, or what to do when there is none, and an arrow for the menu. */
void drawDisplay(NVGcontext* vg, Rect r, const std::string& name, const char* otherwise) {
	float y = r.y + r.h / 2, right = r.x + r.w - PAD;
	nvgSave(vg);
	nvgIntersectScissor(vg, r.x, r.y, r.w - 3 * PAD, r.h);
	text(vg, name.empty() ? otherwise : name, r.x + PAD, y, DISPLAY_TEXT * MONO_SCALE, NVG_ALIGN_LEFT, name.empty() ? QUIET : INK);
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
	for (int c = 0; c < COLUMNS; c++) {
		const Range& range = columns[c].range;
		Point center = knob(c + 1);
		arc(vg, center, 0, 1, DARK);
		if (patched[c]) drawCvRing(vg, center, cvAmounts[c]);
		else if (velocityMode) drawVelocityRing(vg, center, range, settings.volts[c], settings.velocity[c]);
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
		// The number and the knob, then the jack, each with its part of the line. The name between them is faint by itself.
		const float left = columnX(c + 1) - COLUMN_WIDTH / 2, top = KNOB_NUMBERS - 5, below = LABELS + JOIN_GAP;
		shade({left, top, COLUMN_WIDTH, LABELS - JOIN_GAP - top}, PANEL);
		shade({left, below, COLUMN_WIDTH, IN_JACKS + 13 - below}, PANEL);
		const float outTop = OUT_JACKS - 13, outBottom = OUT_LABELS + 5;
		shade(around(columnX(c + 1), (outTop + outBottom) / 2, 26, outBottom - outTop), PLATE);
	}
	// The velocity jack, and the captions of it and the touch strip. The strip itself still plays.
	if (!velocityMode) {
		const float top = VELOCITY_IN.y - 16, captions = PLAY_CAPTIONS - 5, bottom = PLAY_CAPTIONS + 5;
		shade({6, top, STRENGTH_STRIP.x - 10 - 6, bottom - top}, PANEL);
		shade({STRENGTH_STRIP.x - 2, captions, STRENGTH_STRIP.w + 4, bottom - captions}, PANEL);
	}
}

void DrumCvScreen::drawLit(NVGcontext* vg, const Fonts& fonts) const {
	nvgSave(vg);
	nvgFontFaceId(vg, fonts.mono);
	drawDisplay(vg, MODULE, module, "Choose a module");
	drawDisplay(vg, SOUND, sound, "Choose a sound");
	if (showsNoteHint) text(vg, "Notes", NOTE.x + NOTE_PAD, center(NOTE).y, DISPLAY_TEXT * MONO_SCALE, NVG_ALIGN_LEFT, QUIET);

	modeNames(vg, fonts, MODE_SWITCH, velocityMode);
	nvgRestore(vg);
}
