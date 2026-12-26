// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"

/** VCV's own slide switch for a mode parameter. It is up for VELOCITY, which is 1, and
down for DRIFT, which is 0. The module changes the mode itself. */
struct ModeSwitch : CKSS {
	std::function<void()> toggle;
	std::function<void(ui::Menu*)> fillMenu;

	void onDragStart(const DragStartEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && toggle) toggle();
	}
	void onDoubleClick(const DoubleClickEvent& e) override {}
	void onDragEnd(const DragEndEvent& e) override {}
	void appendContextMenu(ui::Menu* menu) override {
		if (fillMenu) fillMenu(menu);
	}
};
