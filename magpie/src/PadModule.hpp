// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <rack.hpp>
#include "PadCore.hpp"

/** The engine side of every pad strip, whatever its width. */
struct PadModule : rack::engine::Module {
	// Patches save cables by these numbers, so new ones go at the end.
	enum ParamId { TRIG_PARAM, PARAMS_LEN };
	enum InputId { TRIG_INPUT, LEFT_INPUT, RIGHT_INPUT, VELOCITY_INPUT, INPUTS_LEN };
	enum OutputId {
		TRIG_OUTPUT,
		LEFT_OUTPUT = TRIG_OUTPUT + pad::TRIGGER_OUTS,
		RIGHT_OUTPUT,
		VELOCITY_OUTPUT,
		OUTPUTS_LEN = VELOCITY_OUTPUT + pad::VELOCITY_OUTS
	};
	enum LightId { HIT_LIGHT, LIGHTS_LEN };
	enum TextId { NAME_TEXT, NOTES_TEXT, TEXTS_LEN };

	pad::Trigger trigger;
	pad::StartupMute startupMute;
	pad::VelocityHold velocity;

	PadModule();
	void process(const ProcessArgs& args) override;
	void processBypass(const ProcessArgs& args) override;
	void onReset(const ResetEvent& e) override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* root) override;

	const std::string& getText(int id) const { return texts[id]; }
	void setText(int id, const std::string& text);
	/** Sets a text the user typed, as one undo step per burst of typing. */
	void editText(int id, const std::string& text);
	/** Goes up whenever a text changes, so that text boxes can follow. */
	int getTextRevision() const { return textRevision; }

private:
	/** Returns whether a hit began. */
	bool processTrigger(bool button, float dt);
	void processVelocity(bool hit, float dt);
	void processAudio(bool hit, float dt);

	std::string texts[TEXTS_LEN];
	int textRevision = 0;
};
