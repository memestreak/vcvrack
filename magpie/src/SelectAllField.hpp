// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>

/** Rack's text field, where a double-click selects all the text. */
struct SelectAllField : rack::ui::TextField {
	void onDoubleClick(const DoubleClickEvent& e) override {
		selectAll();
		keepsSelection = true;
	}
	/** Each press starts a drag, just before Rack tells of a double-click. */
	void onDragStart(const DragStartEvent& e) override {
		keepsSelection = false;
		TextField::onDragStart(e);
	}
	/** Dragging moves the cursor, but the mouse may shake a little during a double-click. */
	void onDragHover(const DragHoverEvent& e) override {
		const int before = cursor;
		TextField::onDragHover(e);
		if (keepsSelection) cursor = before;
	}

private:
	bool keepsSelection = false;
};
