// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"
#include "Drawing.hpp"
#include "Layout.hpp"

/** The round button, which lights up on every hit with the module's first light. */
struct HitButton : app::Switch {
	int lightId = 0;

	HitButton() {
		momentary = true;
		setRadius(standard::BUTTON_SIZE / 2);
	}
	void setRadius(float radius) { box.size = Vec(2 * radius, 2 * radius); }
	void draw(const DrawArgs& args) override {
		const float radius = box.size.x / 2;
		drawing::roundButton(args.vg, radius, radius, radius, drawing::ORANGE);
		Switch::draw(args);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && module) {
			float glow = math::clamp(module->lights[lightId].getBrightness(), 0.f, 1.f);
			const float radius = box.size.x / 2;
			if (glow > 0.f)
				drawing::dot(args.vg, radius, radius, drawing::buttonFace(radius), nvgRGBAf(1.f, 0.88f, 0.78f, 0.85f * glow));
		}
		Switch::drawLayer(args, layer);
	}
};
