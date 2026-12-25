// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "CaptureScreen.hpp"
#include "CaptureLayout.hpp"
#include "Drawing.hpp"

using namespace capture;
using namespace drawing;
namespace layout = capturelayout;
using standard::Point;
using standard::Rect;

namespace {

constexpr float FAINT = 0.3f;

NVGcolor faintUnless(bool strong, NVGcolor color) { return strong ? color : nvgTransRGBAf(color, FAINT); }

/** A mirrored bar for each part of the take, as tall as it is loud. */
void drawWaveform(NVGcontext* vg, Rect slot, const Take& take, float loudest, NVGcolor color) {
	const float LEFT = 5, MIDDLE = 28, HALF_HEIGHT = 14;
	float width = (slot.w - 2 * LEFT) / Take::BARS;
	nvgBeginPath(vg);
	for (int i = 0; i < Take::BARS; i++) {
		float half = std::max(HALF_HEIGHT * take.bars[i] / loudest, 0.35f);
		nvgRect(vg, slot.x + LEFT + i * width, slot.y + MIDDLE - half, width, 2 * half);
	}
	nvgFillColor(vg, color);
	nvgFill(vg);
}

} // namespace

bool CaptureScreen::hasTakes() const {
	return std::any_of(takes.begin(), takes.end(), [](const TakePtr& take) { return bool(take); });
}

std::string CaptureScreen::fitStatus(NVGcontext* vg, const std::string& status) {
	const float WIDTH = layout::STATUS.w - 8;
	nvgFontSize(vg, layout::STATUS_TEXT * EM);
	nvgTextLetterSpacing(vg, 0);
	std::string fitted = status;
	int length = rack::string::UTF8Length(status);
	for (int kept = length - 1; kept > 0 && nvgTextBounds(vg, 0, 0, fitted.c_str(), NULL, NULL) > WIDTH; kept--) {
		int tail = kept / 2, head = kept - tail;
		fitted = status.substr(0, rack::string::UTF8CodepointPos(status, head)) + "…" + status.substr(rack::string::UTF8CodepointPos(status, length - tail));
	}
	return fitted;
}

void CaptureScreen::drawBody(NVGcontext* vg) const {
	nvgSave(vg);
	for (Rect key : {layout::FEWER, layout::MORE, layout::VARIATION_MODE, layout::VELOCITY_MODE, layout::CAPTURE, layout::PLAY, layout::CLEAR, layout::SAVE}) box(vg, key, drawing::PLATE);
	nvgRestore(vg);
}

void CaptureScreen::drawLit(NVGcontext* vg, const Fonts& fonts) const {
	nvgSave(vg);
	nvgFontFaceId(vg, fonts.mono);
	if (showsNameHint) text(vg, "Name of the sound", layout::NAME.x + 6, center(layout::NAME).y, layout::DISPLAY_TEXT * MONO_SCALE, NVG_ALIGN_LEFT, nvgTransRGBAf(QUIET, 0.6f));
	nvgFontFaceId(vg, fonts.medium);
	Point status = center(layout::STATUS);
	text(vg, fitStatus(vg, this->status), status.x, status.y, layout::STATUS_TEXT, NVG_ALIGN_CENTER, warns ? AMBER : INK);
	Point count = center(layout::LAYERS);
	text(vg, rack::string::f("%d", layers), count.x, count.y, layout::DISPLAY_TEXT, NVG_ALIGN_CENTER, INK);

	// Minus and plus.
	auto sign = [&](Rect key, bool plus, bool works) {
		Point p = center(key);
		box(vg, {p.x - 4, p.y - 0.75f, 8, 1.5f}, faintUnless(works, INK), 0);
		if (plus) {
			box(vg, {p.x - 0.75f, p.y - 4, 1.5f, 3.25f}, faintUnless(works, INK), 0);
			box(vg, {p.x - 0.75f, p.y + 0.75f, 1.5f, 3.25f}, faintUnless(works, INK), 0);
		}
	};
	sign(layout::FEWER, false, layers > 1 && !recording);
	sign(layout::MORE, true, layers < SLOTS && !recording);

	float loudest = 0;
	for (const TakePtr& take : takes)
		if (take) loudest = std::max(loudest, take->peak);
	nvgFontFaceId(vg, fonts.bold);
	for (int i = 0; i < SLOTS; i++) {
		Rect slot = layout::slot(i);
		bool used = takes[i] || i < layers; // or about to be
		bool chosen = takes[i] && selection.chosen[i];
		if (chosen) box(vg, slot, nvgTransRGBAf(INK, 0.2f));
		text(vg, rack::string::f("%d", i + 1), slot.x + 5, slot.y + 8, layout::LABEL_TEXT, NVG_ALIGN_LEFT, faintUnless(used, i == selectedPad ? BLUE : INK));
		if (takes[i] && loudest > 0) drawWaveform(vg, slot, *takes[i], loudest, faintUnless(!replacing || i < newTakes, velocityMode ? LAVENDER : ORANGE));
		if (i != active && !chosen && i != selectedPad) continue;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, slot.x + 0.75f, slot.y + 0.75f, slot.w - 1.5f, slot.h - 1.5f, 2.5f);
		nvgStrokeWidth(vg, 1.5f);
		nvgStrokeColor(vg, i == active ? ORANGE : chosen ? INK : faintUnless(used, BLUE));
		nvgStroke(vg);
	}

	auto key = [&](Rect r, const char* name, NVGcolor color, float offset = 0) { text(vg, name, center(r).x + offset, center(r).y, layout::LABEL_TEXT, NVG_ALIGN_CENTER, color); };
	auto mode = [&](Rect r, const char* name, bool lit, NVGcolor light) {
		if (lit) box(vg, r, light);
		key(r, name, lit ? DARK : INK);
	};
	mode(layout::VARIATION_MODE, "VARIATION", !velocityMode, ORANGE);
	mode(layout::VELOCITY_MODE, "VELOCITY", velocityMode, LAVENDER);
	key(layout::CAPTURE, recording ? "CANCEL" : "CAPTURE", RED);

	bool works = hasTakes() && !recording;
	NVGcolor usable = faintUnless(works, INK), symbol = faintUnless(works, playingAll ? RED : GREEN);
	const float ICON = 7;
	Rect play = layout::PLAY;
	key(play, playingAll ? "STOP" : "PLAY", usable, 6);
	Point icon{play.x + 8.5f, center(play).y};
	if (playingAll) box(vg, {icon.x, icon.y - ICON / 2, ICON, ICON}, symbol, 0);
	else {
		nvgBeginPath(vg);
		nvgMoveTo(vg, icon.x, icon.y - ICON / 2);
		nvgLineTo(vg, icon.x + ICON, icon.y);
		nvgLineTo(vg, icon.x, icon.y + ICON / 2);
		nvgClosePath(vg);
		nvgFillColor(vg, symbol);
		nvgFill(vg);
	}
	key(layout::CLEAR, "CLEAR", usable);
	key(layout::SAVE, "SAVE", usable);
	nvgRestore(vg);
}
