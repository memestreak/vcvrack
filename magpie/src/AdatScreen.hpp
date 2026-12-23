// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <string>
#include <nanovg.h>

/** The words on ADAT CV 8's displays, drawn over the panel art. */
struct AdatScreen {
	std::string driver, device, rate, block, out, in, status;
	bool warning = false;

	/** Draws everything, in the panel's coordinates. */
	void draw(NVGcontext* vg, int font) const;
};
