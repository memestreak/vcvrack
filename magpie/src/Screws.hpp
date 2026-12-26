// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"
#include "Layout.hpp"

/** VCV's silver screws in the four corners. The panel has to be set already. */
inline void addScrews(app::ModuleWidget* widget) {
	for (int i = 0; i < 4; i++) {
		standard::Point p = standard::screw(i, widget->box.size.x);
		widget->addChild(createWidget<ScrewSilver>(Vec(p.x, p.y)));
	}
}
