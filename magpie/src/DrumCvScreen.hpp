// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>
#include "Drawing.hpp"
#include "DrumCvCore.hpp"
#include "Layout.hpp"

/** Everything on Drum CV that changes, apart from the texts that can be typed.
It knows nothing of the module, so the drawing test can draw it too. */
struct DrumCvScreen {
	std::string module, sound;
	drumcv::Columns columns = drumcv::defaultColumns();
	drumcv::Settings settings;
	/** Whether hits change by velocity. If not, they vary at random. */
	bool velocityMode = false;
	/** The CVs with a cable in their input. Their rings show the input's amount. */
	std::array<bool, drumcv::COLUMNS> patched = {};
	/** From -1 to 1. */
	drumcv::Numbers cvAmounts = {};
	/** How bright each strength button still is from being pressed, from 0 to 1. */
	std::array<float, drumcv::STRENGTHS> pressed = {};
	/** The column whose ring is in use, so that its amount shows, or -1.
	The CVs are 1 to 10. */
	int ringInUse = -1;

	/** Whether the note is empty, and not being typed. */
	bool showsNoteHint = true;

	/** How strong something that isn't used is drawn. */
	static constexpr float FAINT = 0.3f;

	/** Knobs and buttons, which get dark with the room. */
	void drawBody(NVGcontext* vg) const;
	/** Texts and lit parts, which don't. */
	void drawLit(NVGcontext* vg, const drawing::Fonts& fonts) const;
	/** Over the jacks and lettering: fades what isn't used. */
	void drawShade(NVGcontext* vg) const;

private:
	std::string readoutText(int column) const;
};
