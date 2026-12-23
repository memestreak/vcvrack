// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "plugin.hpp"
#include "Layout.hpp"
#include "PadModule.hpp"
#include "TextBox.hpp"

namespace {

struct Jack : app::SvgPort {
	Jack(const std::string& file) {
		setSvg(Svg::load(asset::plugin(pluginInstance, file)));
		shadow->opacity = 0.f;
	}
};
struct TriggerJack : Jack { TriggerJack() : Jack("res/JackTrigger.svg") {} };
struct VelocityJack : Jack { VelocityJack() : Jack("res/JackVelocity.svg") {} };
struct AudioJack : Jack { AudioJack() : Jack("res/JackAudio.svg") {} };

/** The flat round button, which lights up on every hit. */
struct HitButton : app::Switch {
	HitButton() {
		momentary = true;
		box.size = Vec(standard::BUTTON_SIZE, standard::BUTTON_SIZE);
	}
	void fillCircle(NVGcontext* vg, NVGcolor color) {
		nvgBeginPath(vg);
		nvgCircle(vg, box.size.x / 2, box.size.y / 2, box.size.x / 2);
		nvgFillColor(vg, color);
		nvgFill(vg);
	}
	void draw(const DrawArgs& args) override {
		fillCircle(args.vg, nvgRGB(0xe4, 0x63, 0x2d));
		Switch::draw(args);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && module) {
			float glow = math::clamp(module->lights[PadModule::HIT_LIGHT].getBrightness(), 0.f, 1.f);
			if (glow > 0.f)
				fillCircle(args.vg, nvgRGBAf(1.f, 0.88f, 0.78f, 0.85f * glow));
		}
		Switch::drawLayer(args, layer);
	}
};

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

		TextBox* name = addText(module, PadModule::NAME_TEXT, standard::NAME, standard::NAME_SIZE);
		TextBox* notes = addText(module, PadModule::NOTES_TEXT, standard::NOTES, standard::NOTES_SIZE);
		name->nextField = name->prevField = notes;
		notes->nextField = notes->prevField = name;

		addInput(createInputCentered<TriggerJack>(at(standard::TRIG_IN), module, PadModule::TRIG_INPUT));
		addParam(createParamCentered<HitButton>(at(standard::BUTTON), module, PadModule::TRIG_PARAM));
		for (int i = 0; i < pad::TRIGGER_OUTS; i++)
			addOutput(createOutputCentered<TriggerJack>(at(standard::TRIG_OUT[i]), module, PadModule::TRIG_OUTPUT + i));
		addInput(createInputCentered<VelocityJack>(at(standard::VELOCITY_IN), module, PadModule::VELOCITY_INPUT));
		for (int i = 0; i < pad::VELOCITY_OUTS; i++)
			addOutput(createOutputCentered<VelocityJack>(at(standard::VELOCITY_OUT[i]), module, PadModule::VELOCITY_OUTPUT + i));
		for (int i = 0; i < 2; i++) {
			addInput(createInputCentered<AudioJack>(at(standard::AUDIO_IN[i]), module, PadModule::LEFT_INPUT + i));
			addOutput(createOutputCentered<AudioJack>(at(standard::AUDIO_OUT[i]), module, PadModule::LEFT_OUTPUT + i));
		}
	}
};

} // namespace

Model* modelPadStrip = createModel<PadModule, PadStripWidget>("PadStrip");
