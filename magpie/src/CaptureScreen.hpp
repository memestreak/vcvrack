// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>
#include "CaptureFiles.hpp"
#include "Drawing.hpp"

/** Everything on Capture that changes, apart from the name. It knows nothing of
the module, so the drawing test can draw it too. */
struct CaptureScreen {
	bool showsNameHint = true;
	/** For the next recording. */
	int layers = capture::DEFAULT_LAYERS;
	/** Whether takes differ by velocity. If not, by variation. */
	bool velocityMode = false;
	std::array<capture::TakePtr, capture::SLOTS> takes;
	capture::Selection selection;
	/** The pad that TRIG IN plays. */
	int selectedPad = 0;
	/** The slot being recorded, played or hit, or -1. */
	int active = -1;
	bool recording = false, playingAll = false;
	/** The takes shown are about to be replaced, except the first `newTakes`, which are new. */
	bool replacing = false;
	int newTakes = 0;
	std::string status;
	bool warns = false;

	/** Keys, which get dark with the room. */
	void drawBody(NVGcontext* vg) const;
	/** Texts and lit parts, which don't. */
	void drawLit(NVGcontext* vg, const drawing::Fonts& fonts) const;
	/** The status line, without its middle if a long name makes it too wide. The end
	stays, since a saved sound's number is there. */
	static std::string fitStatus(NVGcontext* vg, const std::string& status);

private:
	bool hasTakes() const;
};
