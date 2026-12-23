// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real Rack module object, without Rack running.
#include "PadModule.hpp"
#include "check.hpp"

using namespace rack;
Plugin* pluginInstance = nullptr;

/** What a cable carries: nothing beyond the output's own channels. */
static float heard(engine::Output& output, int c) {
	return c < output.getChannels() ? output.getVoltage(c) : 0.f;
}

int main() {
	Context* context = new Context;
	contextSet(context);
	context->engine = new engine::Engine;
	context->history = new history::State;

	auto* m = new PadModule;
	m->id = 42;
	engine::Module::ProcessArgs args{48000.f, 1.f / 48000, 0};
	typedef PadModule P;

	// Silent at first, then exactly the sound that comes in.
	m->inputs[P::LEFT_INPUT].channels = m->outputs[P::LEFT_OUTPUT].channels = 1;
	m->inputs[P::LEFT_INPUT].voltages[0] = 5;
	for (int i = 0; i < 9600; i++) {
		m->process(args);
		CHECK(m->outputs[P::LEFT_OUTPUT].getVoltage() == 0.f);
	}
	for (int i = 0; i < 4 * 48000; i++) m->process(args);
	CHECK(m->outputs[P::LEFT_OUTPUT].getVoltage() == 5.f);

	// All 16 ways to connect the four audio jacks, mono and polyphonic.
	for (int channels : {1, 3})
		for (int cables = 0; cables < 16; cables++) {
			bool inL = cables & 1, inR = cables & 2, outL = cables & 4, outR = cables & 8;
			m->inputs[P::LEFT_INPUT].channels = inL ? channels : 0;
			m->inputs[P::RIGHT_INPUT].channels = inR ? channels : 0;
			m->outputs[P::LEFT_OUTPUT].channels = outL;
			m->outputs[P::RIGHT_OUTPUT].channels = outR;
			for (int c = 0; c < channels; c++) {
				m->inputs[P::LEFT_INPUT].voltages[c] = inL ? 2.f + c : 0.f;
				m->inputs[P::RIGHT_INPUT].voltages[c] = inR ? -7.f + c : 0.f;
			}
			m->process(args);
			for (int c = 0; c < channels; c++) {
				float l = 2.f + c, r = -7.f + c;
				float right = inR ? r : inL ? l : 0.f;
				float left = outR ? (inL ? l : 0.f) : inL && inR ? (l + r) / 2 : inL ? l : right;
				if (outL) CHECK(heard(m->outputs[P::LEFT_OUTPUT], c) == left);
				if (outR) CHECK(heard(m->outputs[P::RIGHT_OUTPUT], c) == right);
			}
		}
	// Mono left with a three-channel right mixes into all three.
	m->inputs[P::LEFT_INPUT].channels = 1;
	m->inputs[P::RIGHT_INPUT].channels = 3;
	m->inputs[P::LEFT_INPUT].voltages[0] = 4;
	for (int c = 0; c < 3; c++) m->inputs[P::RIGHT_INPUT].voltages[c] = 2.f * c;
	m->outputs[P::LEFT_OUTPUT].channels = 1;
	m->outputs[P::RIGHT_OUTPUT].channels = 0;
	m->process(args);
	CHECK(m->outputs[P::LEFT_OUTPUT].getChannels() == 3);
	for (int c = 0; c < 3; c++) CHECK(m->outputs[P::LEFT_OUTPUT].getVoltage(c) == 2.f + c);

	// The button reaches all four outputs with no cable in, and the light comes on.
	for (int i = 0; i < 4; i++) m->outputs[P::TRIG_OUTPUT + i].channels = 1;
	m->process(args);
	m->params[P::TRIG_PARAM].setValue(1);
	m->process(args);
	for (int i = 0; i < 4; i++) CHECK(m->outputs[P::TRIG_OUTPUT + i].getVoltage() == 10.f);
	CHECK(m->lights[P::HIT_LIGHT].getBrightness() == 1.f);
	m->params[P::TRIG_PARAM].setValue(0);
	for (int i = 0; i < 48000; i++) m->process(args);
	CHECK(m->outputs[P::TRIG_OUTPUT].getVoltage() == 0.f && m->lights[P::HIT_LIGHT].getBrightness() < 0.01f);
	// Bypassed, a cable still triggers and the button doesn't.
	m->params[P::TRIG_PARAM].setValue(1);
	m->processBypass(args);
	CHECK(m->outputs[P::TRIG_OUTPUT].getVoltage() == 0.f);
	m->inputs[P::TRIG_INPUT].channels = 1;
	m->inputs[P::TRIG_INPUT].voltages[0] = 6;
	m->processBypass(args);
	CHECK(m->outputs[P::TRIG_OUTPUT + 3].getVoltage() == 6.f);

	// Saved patches find their cables by these numbers.
	CHECK(P::TRIG_INPUT == 0 && P::LEFT_INPUT == 1 && P::RIGHT_INPUT == 2 && P::VELOCITY_INPUT == 3);
	CHECK(P::TRIG_OUTPUT == 0 && P::LEFT_OUTPUT == 4 && P::RIGHT_OUTPUT == 5 && P::VELOCITY_OUTPUT == 6 && P::OUTPUTS_LEN == 9);

	// Velocity leaves all three outputs in the same step as the trigger, for the
	// cable and the button alike. With no velocity cable every hit is full.
	auto velocities = [&](float volts) {
		for (int i = 0; i < 3; i++) CHECK(m->outputs[P::VELOCITY_OUTPUT + i].getVoltage() == volts);
	};
	auto rest = [&]() {
		m->params[P::TRIG_PARAM].setValue(0);
		m->inputs[P::TRIG_INPUT].voltages[0] = 0;
		for (int i = 0; i < 4800; i++) m->process(args);
	};
	for (int i = 0; i < 3; i++) m->outputs[P::VELOCITY_OUTPUT + i].channels = 1;
	rest();
	velocities(10);
	m->inputs[P::VELOCITY_INPUT].channels = 1;
	for (float volts : {0.08f, 4.f, 10.f, 1.5f})
		for (bool button : {false, true}) {
			m->inputs[P::VELOCITY_INPUT].voltages[0] = volts;
			(button ? m->params[P::TRIG_PARAM].value : m->inputs[P::TRIG_INPUT].voltages[0]) = button ? 1 : 10;
			m->process(args);
			CHECK(m->outputs[P::TRIG_OUTPUT].getVoltage() == 10.f);
			velocities(volts);
			rest();
			m->inputs[P::VELOCITY_INPUT].voltages[0] = 9;
			rest();
			velocities(volts);
		}
	json_t* before = m->dataToJson();
	m->inputs[P::VELOCITY_INPUT].channels = 0;
	m->inputs[P::VELOCITY_INPUT].voltages[0] = 0;
	m->params[P::TRIG_PARAM].setValue(1);
	m->process(args);
	velocities(10);
	rest();
	m->dataFromJson(before);
	m->process(args);
	velocities(1.5f);

	// Texts survive saving, and undo in bursts.
	context->engine->addModule(m);
	history::State* h = context->history;
	for (const char* s : {"S", "Sn", "Snare"}) m->editText(P::NAME_TEXT, s);
	m->editText(P::NOTES_TEXT, "Tight\n\xC3\xA9 \"dry\"");
	CHECK(h->actions.size() == 2 && !h->isSaved());
	json_t* saved = m->dataToJson();
	h->undo();
	CHECK(m->getText(P::NOTES_TEXT) == "" && m->getText(P::NAME_TEXT) == "Snare");
	h->undo();
	CHECK(m->getText(P::NAME_TEXT) == "");
	h->redo();
	CHECK(m->getText(P::NAME_TEXT) == "Snare");
	// Typing right after a save makes the patch unsaved again.
	h->setSaved();
	m->editText(P::NAME_TEXT, "Snare 2");
	CHECK(!h->isSaved());
	m->dataFromJson(saved);
	CHECK(m->getText(P::NAME_TEXT) == "Snare" && m->getText(P::NOTES_TEXT) == "Tight\n\xC3\xA9 \"dry\"");
	m->onReset(engine::Module::ResetEvent());
	CHECK(m->getText(P::NAME_TEXT) == "" && m->getText(P::NOTES_TEXT) == "");
	printf("module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
