// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "AdatScreen.hpp"
#include "AdatLayout.hpp"

using namespace adatlayout;

static constexpr float PAD = 6;
// NanoVG sizes a font by its full height, which in Manrope is 1.366 em.
static constexpr float EM = 1.366f;

/** Draws one line, `size` em tall, cut short with dots if it's wider than `width`. */
static void line(NVGcontext* vg, std::string text, float x, float y, float width, float size, int align, NVGcolor color) {
	nvgFontSize(vg, size * EM);
	nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, color);
	auto tooWide = [&](const std::string& s) { return nvgTextBounds(vg, 0, 0, s.c_str(), NULL, NULL) > width; };
	if (tooWide(text)) {
		while (!text.empty() && tooWide(text + "…")) {
			// Whole characters: UTF-8 continuation bytes go with their first one.
			while (text.size() > 1 && (text.back() & 0xC0) == 0x80) text.pop_back();
			text.pop_back();
		}
		text += "…";
	}
	nvgText(vg, x, y, text.c_str(), NULL);
}

void AdatScreen::draw(NVGcontext* vg, int font) const {
	const NVGcolor ink = nvgRGB(0xe8, 0xe8, 0xe7), quiet = nvgRGB(0x9a, 0x95, 0x90), amber = nvgRGB(0xff, 0xc5, 0x31);
	nvgSave(vg);
	nvgFontFaceId(vg, font);
	nvgTextLetterSpacing(vg, 0);
	auto row = [&](const std::string& text, Rect r) {
		line(vg, text, r.x + PAD, r.y + r.h / 2, r.w - 2 * PAD, DISPLAY_TEXT, NVG_ALIGN_LEFT, ink);
	};
	row(driver, DRIVER);
	row(device, DEVICE);
	row(rate, RATE);
	row(block, BLOCK);
	line(vg, out, OUT_TEXT, OUT_LABEL.y, OUT_RANGE.x + OUT_RANGE.w - OUT_TEXT, DISPLAY_TEXT, NVG_ALIGN_LEFT, ink);
	line(vg, in, IN_TEXT, IN_LABEL.y, IN_RANGE.x + IN_RANGE.w - IN_TEXT, DISPLAY_TEXT, NVG_ALIGN_LEFT, ink);
	line(vg, status, STATUS.x, STATUS.y, WIDTH - 12, HEADING_TEXT, NVG_ALIGN_CENTER, warning ? amber : quiet);
	nvgRestore(vg);
}
