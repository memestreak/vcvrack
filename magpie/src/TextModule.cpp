// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "TextModule.hpp"

using namespace rack;

namespace {

struct TextEdit : history::ModuleAction {
	static constexpr double BURST_SECONDS = 1.0;
	int textId = 0;
	std::string oldText, newText;
	double time = 0;

	void apply(const std::string& text) {
		if (auto* module = dynamic_cast<TextModule*>(APP->engine->getModule(moduleId))) {
			module->setText(textId, text);
			module->onTextEdited(textId);
		}
	}
	void undo() override { apply(oldText); }
	void redo() override { apply(newText); }
};

} // namespace

void TextModule::setText(int id, const std::string& text) {
	if (texts[id] == text) return;
	texts[id] = text;
	textRevision++;
}

void TextModule::editText(int id, const std::string& text) {
	if (texts[id] == text) return;
	history::State* history = APP->history;
	double now = system::getTime();
	bool atEnd = !history->actions.empty() && history->actionIndex == (int) history->actions.size();
	auto* last = atEnd ? dynamic_cast<TextEdit*>(history->actions.back()) : nullptr;
	// Never grow a step the patch was saved at, or Rack would think it's saved.
	if (last && last->moduleId == this->id && last->textId == id && last->newText == texts[id]
	    && now - last->time < TextEdit::BURST_SECONDS && history->savedIndex != history->actionIndex) {
		last->newText = text;
		last->time = now;
	}
	else {
		auto* edit = new TextEdit;
		edit->name = textEditName(id);
		edit->moduleId = this->id;
		edit->textId = id;
		edit->oldText = texts[id];
		edit->newText = text;
		edit->time = now;
		history->push(edit);
	}
	setText(id, text);
	onTextEdited(id);
}
