// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"

/** Draws an upright picture turned on its side, with its top at the right. */
inline void drawSideways(NVGcontext* vg, NSVGimage* picture, float height) {
	nvgSave(vg);
	nvgTranslate(vg, height, 0);
	nvgRotate(vg, M_PI / 2);
	window::svgDraw(vg, picture);
	nvgRestore(vg);
}

/** VCV's own slide switch on its side, for a mode parameter. It is at the right for
VELOCITY, which is 1, and at the left for DRIFT, which is 0. The module changes the mode
itself. */
struct ModeSwitch : CKSS {
	std::function<void()> toggle;
	/** For a Cmd-click (Ctrl on Windows and Linux). Without it, that toggles too. */
	std::function<void()> commandClick;
	std::function<void(ui::Menu*)> fillMenu;

	ModeSwitch() {
		box.size = Vec(box.size.y, box.size.x);
		fb->hide(); // the upright picture, with its shadow
	}
	/** Not through Rack's framebuffer, which can't be turned. Rack adds its square when the
	switch is mapped to MIDI. */
	void draw(const DrawArgs& args) override {
		engine::ParamQuantity* quantity = getParamQuantity();
		int frame = quantity && quantity->getValue() > 0.5f ? 1 : 0;
		drawSideways(args.vg, frames[frame]->handle, box.size.x);
		CKSS::draw(args);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS) withCommand = (e.mods & RACK_MOD_MASK) == RACK_MOD_CTRL;
		CKSS::onButton(e);
	}
	void onDragStart(const DragStartEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		if (withCommand && commandClick) commandClick();
		else if (toggle) toggle();
	}
	void onDoubleClick(const DoubleClickEvent& e) override {}
	void onDragEnd(const DragEndEvent& e) override {}
	void appendContextMenu(ui::Menu* menu) override {
		if (fillMenu) fillMenu(menu);
	}

private:
	bool withCommand = false;
};
