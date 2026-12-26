// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "plugin.hpp"
#include "HitButton.hpp"
#include "Screws.hpp"
#include "Layout.hpp"
#include "PadModule.hpp"
#include "TextBox.hpp"

namespace {

struct PadStripWidget : app::ModuleWidget {
	static Vec at(standard::Point p) { return Vec(p.x, p.y); }

	TextBox* addText(PadModule* module, int id, standard::Rect r, float size) {
		auto* field = createWidget<TextBox>(Vec(r.x, r.y));
		field->box.size = Vec(r.w, r.h);
		field->module = module;
		field->textId = id;
		field->fontSize = size;
		field->multiline = id == PadModule::NOTES_TEXT;
		addChild(field);
		return field;
	}

	PadStripWidget(PadModule* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/PadStrip.svg")));
		addScrews(this);

		TextBox* name = addText(module, PadModule::NAME_TEXT, standard::NAME, standard::NAME_SIZE);
		TextBox* notes = addText(module, PadModule::NOTES_TEXT, standard::NOTES, standard::NOTES_SIZE);
		name->nextField = name->prevField = notes;
		notes->nextField = notes->prevField = name;

		addInput(createInputCentered<PJ301MPort>(at(standard::TRIG_IN), module, PadModule::TRIG_INPUT));
		addParam(createParamCentered<HitButton>(at(standard::BUTTON), module, PadModule::TRIG_PARAM));
		for (int i = 0; i < pad::TRIGGER_OUTS; i++)
			addOutput(createOutputCentered<PJ301MPort>(at(standard::TRIG_OUT[i]), module, PadModule::TRIG_OUTPUT + i));
		addInput(createInputCentered<PJ301MPort>(at(standard::VELOCITY_IN), module, PadModule::VELOCITY_INPUT));
		for (int i = 0; i < pad::VELOCITY_OUTS; i++)
			addOutput(createOutputCentered<PJ301MPort>(at(standard::VELOCITY_OUT[i]), module, PadModule::VELOCITY_OUTPUT + i));
		for (int i = 0; i < 2; i++) {
			addInput(createInputCentered<PJ301MPort>(at(standard::AUDIO_IN[i]), module, PadModule::LEFT_INPUT + i));
			addOutput(createOutputCentered<PJ301MPort>(at(standard::AUDIO_OUT[i]), module, PadModule::LEFT_OUTPUT + i));
		}
	}
};

} // namespace

Model* modelPadStrip = createModel<PadModule, PadStripWidget>("PadStrip");
