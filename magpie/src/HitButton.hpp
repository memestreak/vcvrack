// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"
#include "Layout.hpp"

/** The flat round button, which lights up on every hit with the module's first light. */
struct HitButton : app::Switch {
	int lightId = 0;

	HitButton() {
		momentary = true;
		setRadius(standard::BUTTON_SIZE / 2);
	}
	void setRadius(float radius) { box.size = Vec(2 * radius, 2 * radius); }
	void fillCircle(NVGcontext* vg, NVGcolor color) {
		nvgBeginPath(vg);
		nvgCircle(vg, box.size.x / 2, box.size.y / 2, box.size.x / 2);
		nvgFillColor(vg, color);
		nvgFill(vg);
	}
	void draw(const DrawArgs& args) override {
		fillCircle(args.vg, nvgRGB(0xf0, 0x8a, 0x3c));
		Switch::draw(args);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && module) {
			float glow = math::clamp(module->lights[lightId].getBrightness(), 0.f, 1.f);
			if (glow > 0.f)
				fillCircle(args.vg, nvgRGBAf(1.f, 0.88f, 0.78f, 0.85f * glow));
		}
		Switch::drawLayer(args, layer);
	}
};
