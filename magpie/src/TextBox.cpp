// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "TextBox.hpp"
#include "Drawing.hpp"

using namespace rack;

extern Plugin* pluginInstance;

TextLayout::TextLayout(NVGcontext* vg, const std::string& text, float size, float width, bool wrap) : size(size) {
	nvgFontSize(vg, size * NANOVG_SIZE);
	nvgTextLetterSpacing(vg, 0);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
	const char *begin = text.c_str(), *end = begin + text.size(), *next = begin;
	if (wrap) {
		NVGtextRow found[16];
		while (int n = nvgTextBreakLines(vg, next, end, width, found, 16)) {
			for (int i = 0; i < n; i++)
				rows.push_back({int(found[i].start - begin), int(found[i].end - begin)});
			next = found[n - 1].next;
		}
		// NanoVG leaves out the empty line after a final line break.
		if (text.empty() || text.back() == '\n')
			rows.push_back({int(text.size()), int(text.size())});
	}
	else {
		rows.push_back({0, int(text.size())});
		this->width = nvgTextBounds(vg, 0, 0, text.c_str(), NULL, NULL);
	}
}

int TextLayout::rowAt(int index) const {
	int row = 0;
	while (row + 1 < (int) rows.size() && rows[row + 1].start <= index) row++;
	return row;
}

float TextLayout::xAt(NVGcontext* vg, const std::string& text, int index) const {
	int start = rows[rowAt(index)].start;
	if (index <= start) return 0;
	return nvgTextBounds(vg, 0, 0, text.c_str() + start, text.c_str() + index, NULL);
}

int TextLayout::indexAt(NVGcontext* vg, const std::string& text, math::Vec pos) const {
	int r = math::clamp((int) std::floor(pos.y / (size * LINE_HEIGHT)), 0, (int) rows.size() - 1);
	const Row& row = rows[r];
	int best = row.start;
	float bestDistance = std::fabs(pos.x);
	for (int i = row.start + 1; i <= row.end; i++) {
		// Only stop between whole UTF-8 characters.
		if (i < (int) text.size() && (text[i] & 0xC0) == 0x80) continue;
		float distance = std::fabs(pos.x - xAt(vg, text, i));
		if (distance < bestDistance) {
			best = i;
			bestDistance = distance;
		}
	}
	return best;
}

int TextBox::loadFont() {
	std::shared_ptr<window::Font> font = APP->window->loadFont(asset::plugin(pluginInstance, fontFile));
	return font ? font->handle : -1;
}

void TextBox::setUpLabel(int textId, size_t maxLength) {
	this->textId = textId;
	this->maxLength = maxLength;
	fontSize = 7.5f;
	smallestSize = 4.5f;
	padX = 1;
	centered = true;
}

void TextBox::useMono() {
	fontFile = "res/fonts/SpaceMono-Regular.ttf";
	baseline = 0.925f; // centers the capitals as drawing::text() does
	fontSize *= drawing::MONO_SCALE;
	smallestSize *= drawing::MONO_SCALE;
}

void TextBox::step() {
	if (module && seenRevision != module->getTextRevision()) {
		seenRevision = module->getTextRevision();
		if (text != module->getText(textId)) {
			syncing = true;
			setText(module->getText(textId));
			syncing = false;
		}
	}
	TextField::step();
}

void TextBox::onChange(const ChangeEvent& e) {
	if (!multiline)
		std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
	if (string::UTF8Length(text) > maxLength) {
		text.resize(string::UTF8CodepointPos(text, maxLength));
		cursor = std::min(cursor, (int) text.size());
		selection = std::min(selection, (int) text.size());
	}
	if (module && !syncing) {
		module->editText(textId, text);
		seenRevision = module->getTextRevision();
	}
	TextField::onChange(e);
}

void TextBox::onSelectKey(const SelectKeyEvent& e) {
	bool pressed = e.action == GLFW_PRESS || e.action == GLFW_REPEAT;
	bool done = e.key == GLFW_KEY_ESCAPE
		|| (!multiline && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER));
	if (pressed && done) {
		e.consume(this);
		APP->event->setSelectedWidget(NULL);
		return;
	}
	TextField::onSelectKey(e);
	// Keep plain keys here, so that typing never reaches Rack's shortcuts.
	if (!e.isConsumed() && (e.mods & RACK_MOD_CTRL) == 0)
		e.consume(this);
}

TextLayout TextBox::layOut(NVGcontext* vg) const {
	float width = inner().x;
	TextLayout layout(vg, text, fontSize, width, multiline);
	if (multiline) return layout;
	if (layout.width <= width) return layout;
	return TextLayout(vg, text, std::max(smallestSize, fontSize * width / layout.width), width, false);
}

math::Vec TextBox::origin(const TextLayout& layout) const {
	if (multiline) return math::Vec(padX, PAD_Y);
	float spare = centered ? std::max(inner().x - layout.width, 0.f) : 0.f;
	return math::Vec(padX + spare / 2, (box.size.y - layout.height()) / 2);
}

int TextBox::getTextPosition(math::Vec mousePos) {
	int font = loadFont();
	if (font < 0) return cursor;
	NVGcontext* vg = APP->window->vg;
	nvgSave(vg);
	nvgFontFaceId(vg, font);
	TextLayout layout = layOut(vg);
	int index = layout.indexAt(vg, text, mousePos.minus(origin(layout)).plus(scroll));
	nvgRestore(vg);
	return index;
}

void TextBox::drawText(NVGcontext* vg, int font, bool editing) {
	math::Vec view = inner();
	nvgSave(vg);
	// Inside the edge that the panel draws, unless the text starts closer to the side.
	const float edgeX = std::min(padX, EDGE);
	nvgIntersectScissor(vg, edgeX, EDGE, box.size.x - 2 * edgeX, box.size.y - 2 * EDGE);
	nvgFontFaceId(vg, font);
	TextLayout layout = layOut(vg);
	float line = layout.size * TextLayout::LINE_HEIGHT;

	math::Vec caret;
	if (editing) {
		caret = math::Vec(layout.xAt(vg, text, cursor), layout.rowAt(cursor) * line);
		// Scroll just enough to keep the cursor in view.
		scroll.x = multiline ? 0 : std::max(0.f, math::clamp(scroll.x, caret.x - view.x, caret.x));
		scroll.y = multiline ? std::max(0.f, math::clamp(scroll.y, caret.y + line - view.y, caret.y)) : 0;
	}
	else {
		scroll = math::Vec();
	}
	math::Vec start = origin(layout).minus(scroll);
	nvgTranslate(vg, start.x, start.y);

	int from = std::min(cursor, selection), to = std::max(cursor, selection);
	for (size_t i = 0; i < layout.rows.size(); i++) {
		const TextLayout::Row& row = layout.rows[i];
		float y = i * line;
		if (editing && from < to && from <= row.end && to > row.start) {
			auto offset = [&](int index) {
				return index <= row.start ? 0.f
					: nvgTextBounds(vg, 0, 0, &text[row.start], text.c_str() + std::min(index, row.end), NULL);
			};
			float x0 = offset(from), x1 = offset(to);
			nvgBeginPath(vg);
			nvgRect(vg, x0, y, std::max(x1 - x0, 1.f), line);
			nvgFillColor(vg, nvgRGB(0x3c, 0x54, 0x70));
			nvgFill(vg);
		}
		nvgFillColor(vg, color);
		if (row.end > row.start)
			nvgText(vg, 0, y + layout.size * baseline, text.c_str() + row.start, text.c_str() + row.end);
	}
	if (editing) {
		nvgBeginPath(vg);
		nvgRect(vg, caret.x, caret.y, 0.8f, line);
		nvgFillColor(vg, nvgRGB(0x7f, 0xb0, 0xe6));
		nvgFill(vg);
	}
	nvgRestore(vg);
}

void TextBox::drawLayer(const DrawArgs& args, int layer) {
	if (layer == 1) {
		int font = loadFont();
		if (font >= 0)
			drawText(args.vg, font, APP->event->selectedWidget == this);
	}
	Widget::drawLayer(args, layer);
}
