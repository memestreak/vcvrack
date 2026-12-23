// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "PadModule.hpp"

using namespace rack;

// The notes are saved as "text", like VCV Notes, so tools that set a module's
// text can set them.
static const char* const TEXT_KEYS[PadModule::TEXTS_LEN] = {"name", "text"};

namespace {

struct TextEdit : history::ModuleAction {
	static constexpr double BURST_SECONDS = 1.0;
	int textId = 0;
	std::string oldText, newText;
	double time = 0;

	void apply(const std::string& text) {
		if (auto* module = dynamic_cast<PadModule*>(APP->engine->getModule(moduleId)))
			module->setText(textId, text);
	}
	void undo() override { apply(oldText); }
	void redo() override { apply(newText); }
};

} // namespace

PadModule::PadModule() {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	configButton(TRIG_PARAM, "Trigger");
	configInput(TRIG_INPUT, "Trigger");
	configInput(VELOCITY_INPUT, "Velocity");
	configInput(LEFT_INPUT, "Left/mono audio");
	configInput(RIGHT_INPUT, "Right audio");
	for (int i = 0; i < pad::TRIGGER_OUTS; i++)
		configOutput(TRIG_OUTPUT + i, string::f("Trigger %d", i + 1));
	for (int i = 0; i < pad::VELOCITY_OUTS; i++)
		configOutput(VELOCITY_OUTPUT + i, string::f("Velocity %d", i + 1));
	configOutput(LEFT_OUTPUT, "Left/mono audio");
	configOutput(RIGHT_OUTPUT, "Right audio");
}

bool PadModule::processTrigger(bool button, float dt) {
	int channels = std::max(1, inputs[TRIG_INPUT].getChannels());
	float out[pad::MAX_CHANNELS];
	bool hit = trigger.process(inputs[TRIG_INPUT].getVoltages(), channels, button, dt, out);
	for (int i = 0; i < pad::TRIGGER_OUTS; i++) {
		outputs[TRIG_OUTPUT + i].setChannels(channels);
		outputs[TRIG_OUTPUT + i].writeVoltages(out);
	}
	lights[HIT_LIGHT].setBrightnessSmooth(hit ? 1.f : 0.f, dt);
	return hit;
}

void PadModule::processVelocity(bool hit, float dt) {
	float held = velocity.process(inputs[VELOCITY_INPUT].getNormalVoltage(pad::VelocityHold::FULL_VOLTS), hit, dt);
	for (int i = 0; i < pad::VELOCITY_OUTS; i++)
		outputs[VELOCITY_OUTPUT + i].setVoltage(held);
}

void PadModule::processAudio(bool hit, float dt) {
	Input &inL = inputs[LEFT_INPUT], &inR = inputs[RIGHT_INPUT];
	Output &outL = outputs[LEFT_OUTPUT], &outR = outputs[RIGHT_OUTPUT];
	bool hasL = inL.isConnected(), hasR = inR.isConnected();
	int channelsR = hasR ? inR.getChannels() : inL.getChannels();
	int channelsL = outR.isConnected() ? inL.getChannels() : std::max(inL.getChannels(), channelsR);
	channelsL = std::max(channelsL, 1);
	channelsR = std::max(channelsR, 1);
	float loudest = 0.f;
	for (Input* input : {&inL, &inR})
		for (int c = 0; c < input->getChannels(); c++)
			loudest = std::max(loudest, std::fabs(input->getVoltage(c)));
	float gain = startupMute.process(loudest, hit, dt);

	outL.setChannels(channelsL);
	outR.setChannels(channelsR);
	for (int c = 0; c < std::max(channelsL, channelsR); c++) {
		// A one-channel side counts for every channel when mixed with a wider one.
		pad::Stereo out = pad::routeAudio(hasL, hasR, outR.isConnected(), inL.getPolyVoltage(c), inR.getPolyVoltage(c));
		if (c < channelsL) outL.setVoltage(out.left * gain, c);
		if (c < channelsR) outR.setVoltage(out.right * gain, c);
	}
}

void PadModule::process(const ProcessArgs& args) {
	bool hit = processTrigger(params[TRIG_PARAM].getValue() > 0.5f, args.sampleTime);
	processVelocity(hit, args.sampleTime);
	processAudio(hit, args.sampleTime);
}

void PadModule::processBypass(const ProcessArgs& args) {
	// Bypassed, only the button stops working: cables stay connected through.
	bool hit = processTrigger(false, args.sampleTime);
	processVelocity(hit, args.sampleTime);
	processAudio(hit, args.sampleTime);
}

void PadModule::onReset(const ResetEvent& e) {
	Module::onReset(e);
	trigger = {};
	velocity = {};
	for (int i = 0; i < TEXTS_LEN; i++)
		setText(i, "");
}

json_t* PadModule::dataToJson() {
	json_t* root = json_object();
	for (int i = 0; i < TEXTS_LEN; i++)
		json_object_set_new(root, TEXT_KEYS[i], json_stringn(texts[i].c_str(), texts[i].size()));
	json_object_set_new(root, "velocity", json_real(velocity.held));
	return root;
}

void PadModule::dataFromJson(json_t* root) {
	json_t* held = json_object_get(root, "velocity");
	if (json_is_number(held))
		velocity.held = math::clamp((float) json_number_value(held), 0.f, pad::VelocityHold::FULL_VOLTS);
	for (int i = 0; i < TEXTS_LEN; i++) {
		json_t* text = json_object_get(root, TEXT_KEYS[i]);
		if (json_is_string(text))
			setText(i, std::string(json_string_value(text), json_string_length(text)));
	}
}

void PadModule::setText(int id, const std::string& text) {
	if (texts[id] == text) return;
	texts[id] = text;
	textRevision++;
}

void PadModule::editText(int id, const std::string& text) {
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
		edit->name = id == NAME_TEXT ? "edit pad name" : "edit pad notes";
		edit->moduleId = this->id;
		edit->textId = id;
		edit->oldText = texts[id];
		edit->newText = text;
		edit->time = now;
		history->push(edit);
	}
	setText(id, text);
}
