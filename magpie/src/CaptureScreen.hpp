// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>
#include "CaptureFiles.hpp"

/** Everything on Capture that changes, apart from the name. It knows nothing of
the module, so the drawing test can draw it too. */
struct CaptureScreen {
	bool showsNameHint = true;
	/** For the next recording. */
	int layers = capture::DEFAULT_LAYERS;
	/** Whether takes differ by velocity. If not, by variation. */
	bool velocityMode = false;
	std::array<capture::TakePtr, capture::SLOTS> takes;
	/** The slot being recorded or played, or -1. */
	int active = -1;
	bool recording = false, playingAll = false;
	/** The takes shown are about to be replaced. */
	bool replacing = false;
	std::string status;
	bool warns = false;

	/** Keys, which get dark with the room. */
	void drawBody(NVGcontext* vg) const;
	/** Texts and lit parts, which don't. */
	void drawLit(NVGcontext* vg, int medium, int bold) const;

private:
	bool hasTakes() const;
};
