// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>
#include "SelectAllField.hpp"
#include "TextModule.hpp"

/** Text laid out in one size, in em as in a design: where each line starts and ends. */
struct TextLayout {
	static constexpr float LINE_HEIGHT = 1.15f, BASELINE = 0.958f;
	// NanoVG sizes a font by its full height, which in Manrope is 1.366 em.
	static constexpr float NANOVG_SIZE = 1.366f;

	struct Row { int start, end; };
	std::vector<Row> rows;
	/** Of a single line. */
	float width = 0;
	float size = 0;

	/** Uses the font already chosen on `vg`. */
	TextLayout(NVGcontext* vg, const std::string& text, float size, float width, bool wrap);
	int rowAt(int index) const;
	float xAt(NVGcontext* vg, const std::string& text, int index) const;
	int indexAt(NVGcontext* vg, const std::string& text, rack::math::Vec pos) const;
	float height() const { return rows.size() * size * LINE_HEIGHT; }
};

/** A plain text box: one font, one size, on the panel's own background. */
struct TextBox : SelectAllField {
	static constexpr float PAD_X = 4, PAD_Y = 4, EDGE = 3;

	TextModule* module = nullptr;
	int textId = 0;
	float fontSize = 10.4f;
	/** A line too long for the box shrinks to fit, down to this size. */
	float smallestSize = 10.4f;
	const char* fontFile = "res/fonts/Manrope-Medium.ttf";
	/** From the top of a line, as a part of the size. */
	float baseline = TextLayout::BASELINE;
	/** Space at the left and right. */
	float padX = PAD_X;
	/** Centers a single line sideways too. */
	bool centered = false;
	/** The most characters that can be typed. */
	size_t maxLength = std::string::npos;
	NVGcolor color = nvgRGB(0xe8, 0xe8, 0xe7);

	/** Makes this a short label in the size of a panel's lettering. */
	void setUpLabel(int textId, size_t maxLength);

	/** Changes to Space Mono, with capitals as tall as the sizes set so far give. */
	void useMono();

	void step() override;
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override;
	void onChange(const ChangeEvent& e) override;
	void onSelectKey(const SelectKeyEvent& e) override;
	int getTextPosition(rack::math::Vec mousePos) override;

	/** Draws the text, with the selection and cursor if `editing`. */
	void drawText(NVGcontext* vg, int font, bool editing);

	/** The layout as shown, using the font already chosen on `vg`. */
	TextLayout layOut(NVGcontext* vg) const;
	/** Where the first line starts. A single line is centered from top to bottom. */
	rack::math::Vec origin(const TextLayout& layout) const;

private:
	int loadFont();
	rack::math::Vec inner() const { return box.size.minus(rack::math::Vec(2 * padX, 2 * PAD_Y)); }

	rack::math::Vec scroll;
	int seenRevision = -1;
	bool syncing = false;
};
