// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>

/** A module with texts that can be edited in a TextBox, each with undo. */
struct TextModule : rack::engine::Module {
	const std::string& getText(int id) const { return texts[id]; }
	virtual void setText(int id, const std::string& text);
	/** Sets a text the user typed, as one undo step per burst of typing. */
	void editText(int id, const std::string& text);
	/** Goes up whenever a text changes, so that text boxes can follow. */
	int getTextRevision() const { return textRevision; }
	/** Called after the user changed a text: by typing, undo or redo, but not by loading. */
	virtual void onTextEdited(int id) {}

protected:
	explicit TextModule(int count) : texts(count) {}
	/** What Rack's Edit menu calls an edit of this text, such as "edit pad name". */
	virtual std::string textEditName(int id) const = 0;

private:
	std::vector<std::string> texts;
	int textRevision = 0;
};
