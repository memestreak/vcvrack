// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"

/** Shows a screen such as DrumCvScreen, which does the drawing. */
template <class Screen>
struct ScreenWidget : widget::TransparentWidget {
	Screen screen;
	void draw(const DrawArgs& args) override { screen.drawBody(args.vg); }
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = [](const char* file) {
			std::shared_ptr<window::Font> font = APP->window->loadFont(asset::plugin(pluginInstance, file));
			return font ? font->handle : -1;
		};
		int medium = font("res/fonts/Manrope-Medium.ttf"), bold = font("res/fonts/Manrope-Bold.ttf");
		if (medium >= 0 && bold >= 0) screen.drawLit(args.vg, medium, bold);
	}
};

/** An unseen button over what a screen draws, for one mouse button. */
struct ClickArea : widget::OpaqueWidget {
	int mouseButton = GLFW_MOUSE_BUTTON_LEFT;
	std::function<void()> click;
	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS || e.button != mouseButton) return;
		click();
		e.consume(this);
	}
};
