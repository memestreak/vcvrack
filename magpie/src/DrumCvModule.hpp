// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <rack.hpp>
#include "DrumCvCore.hpp"
#include "DrumCvPresets.hpp"
#include "TextModule.hpp"

/** The engine side of Drum CV. */
struct DrumCvModule : TextModule {
	// Patches save knobs and cables by these numbers, so new ones go at the end.
	enum ParamId {
		VOLTS_PARAM,
		VELOCITY_PARAM = VOLTS_PARAM + drumcv::COLUMNS,
		VARIATION_PARAM = VELOCITY_PARAM + drumcv::COLUMNS,
		/** The trigger's height and velocity amount, up to version 2.5.4. Unused now. */
		OLD_TRIGGER_PARAMS = VARIATION_PARAM + drumcv::COLUMNS,
		MODE_PARAM = OLD_TRIGGER_PARAMS + 2,
		PLAY_PARAM,
		CV_AMOUNT_PARAM,
		PARAMS_LEN = CV_AMOUNT_PARAM + drumcv::COLUMNS
	};
	enum InputId { TRIG_INPUT, VELOCITY_INPUT, CV_INPUT, INPUTS_LEN = CV_INPUT + drumcv::COLUMNS };
	enum OutputId { TRIG_OUTPUT, CV_OUTPUT, OUTPUTS_LEN = CV_OUTPUT + drumcv::COLUMNS };
	enum LightId { HIT_LIGHT, LIGHTS_LEN };
	enum TextId { LABEL_TEXT, NOTE_TEXT = LABEL_TEXT + drumcv::COLUMNS, TEXTS_LEN };
	static constexpr int SETTLE_MS[3] = {5, 20, 50};

	/** What makes one hit differ from another. In VARIATION, which the panel calls DRIFT, every hit starts
	from the knobs, and the velocity amounts wait unused. In VELOCITY, the variation counts
	only if variesInVelocity(). */
	enum Mode { VARIATION, VELOCITY };

	DrumCvModule();
	void process(const ProcessArgs& args) override;
	void processBypass(const ProcessArgs& args) override;
	void onReset(const ResetEvent& e) override;
	json_t* dataToJson() override;
	void fromJson(json_t* root) override;
	void dataFromJson(json_t* root) override;

	Mode getMode();
	/** This is one undo step. */
	void setMode(Mode mode);
	/** Plays a hit from 0, the softest, to 1, the hardest, and remembers its strength as
	setStrength() does. In VARIATION it is a hit like the trigger button's. */
	void playStrength(float strength);
	/** Sets how hard the trigger button and playHit() hit in VELOCITY, unless a cable in the
	VELOCITY jack does. It starts as the hardest, and patches don't save it, because the
	panel doesn't show it. Does nothing in VARIATION. */
	void setStrength(float strength);
	float getStrength() const { return strength; }
	/** Plays a hit as the trigger button does. */
	void playHit() { hitRequested = true; }
	/** Makes the variation repeatable. */
	void seed(uint32_t seed) { random.state = seed; }

	int getSettleMs() const { return settleMs; }
	void setSettleMs(int ms) { settleMs = ms; }
	bool variesInVelocity() const { return velocityVaries; }
	/** This is one undo step. */
	void setVariesInVelocity(bool varies);

	const drumcv::Column& getColumn(int column) const { return columns[column]; }
	drumcv::Settings getSettings();
	/** Whether a CV has a cable in its input. Then its ring is the input's amount, and
	its velocity and variation amounts wait unused. */
	bool isPatched(int column) { return inputs[CV_INPUT + column].isConnected(); }
	drumcv::Numbers getCvAmounts();
	drumcv::Program getProgram();
	void setText(int id, const std::string& text) override;
	void onTextEdited(int id) override { (id == NOTE_TEXT ? noteEdited : labelsEdited) = true; }
	const std::string& moduleName() const { return presetModule; }
	const std::string& soundName() const { return presetSound; }

	// Each of these is one undo step. None changes the mode.
	void setRange(int column, drumcv::Range range);
	void setUsed(int column, bool used);
	/** Also loads the module's first sound, because voltages meant for another
	module say nothing about this one. Without one, the knobs stay where they are
	as far as the new ranges allow. */
	void loadModule(const drumcv::ModulePreset& preset);
	void loadSound(const drumcv::SoundPreset& sound);
	/** Sets all variation amounts to 0, or all velocity amounts. */
	void resetAmounts(Mode mode);
	/** Sets the variation and velocity amounts to 0. */
	void resetAllAmounts();
	/** Sets the amount that a CV's ring shows to 0. */
	void resetRing(int column);
	/** Whether there is anything for resetAmounts() to do. */
	bool hasAmounts(Mode mode);
	/** Gives a factory module the labels it came with. */
	void restoreLabels(const drumcv::ModulePreset& preset);
	/** Gives a factory sound the note it came with. */
	void restoreNote(const drumcv::SoundPreset& sound);
	/** Shows the names that the current settings were saved under. */
	void setPresetNames(const std::string& module, const std::string& sound, bool ownLabels);

	/** If the user edited labels, saves them all as the drum module's, and shows them in the
	other Drum CVs that have it. Without a drum module on this computer, or if that
	fails, they stay in the patch alone. Not for the engine's events, because it
	looks for other modules. */
	void saveLabels();
	/** Whether the labels are only in this patch because they couldn't be saved. */
	bool couldNotSaveLabels() const { return saveFailed && ownLabels; }

	/** If the user edited the note, saves it as the chosen sound's, and nothing else of the
	sound. Without a sound on this computer, or if that fails, it stays in the patch
	alone. Not for the engine's thread, because it writes a file. */
	void saveNote();
	/** Whether the note is only in this patch because it couldn't be saved. */
	bool couldNotSaveNote() const;

	/** Goes from one program to another. Knobs that are the same in both are left
	alone, so undoing a step never moves a knob that the step didn't. */
	void changeProgram(const drumcv::Program& from, const drumcv::Program& to);
	/** For an undo step that changes the labels as if they were typed. */
	void setLabelsEdited() { labelsEdited = true; }
	void setNoteEdited() { noteEdited = true; }

protected:
	std::string textEditName(int id) const override;

private:
	/** Velocity can arrive slightly later than its trigger, so a hit follows it for
	this long, as Pad Strip does. */
	static constexpr float FOLLOW_SECONDS = 0.001f;

	/** `editsLabels` and `editsNote`: as if they were typed. */
	void edit(const std::string& name, const drumcv::Program& to, bool editsLabels = false, bool editsNote = false);
	void setColumns(const drumcv::Columns& to);
	void updateQuantities(int column);
	struct VariesChange;
	drumcv::CvInputs getCvInputs();
	/** The knobs and rings, with the CV inputs added. */
	drumcv::Settings getPlayed() { return drumcv::withInputs(getSettings(), getCvInputs(), getCvAmounts()); }
	std::array<drumcv::Range, drumcv::COLUMNS> getLimits();
	/** Whether the VELOCITY jack sets the strength. */
	bool followsInput();
	void processHits(float dt);
	void followCvs();

	drumcv::Columns columns;
	std::string presetModule, presetSound;
	/** See Program. */
	bool ownLabels = false;
	/** Since they were last saved. */
	bool labelsEdited = false;
	bool saveFailed = false;
	/** Since it was last saved. */
	bool noteEdited = false;
	/** The module, sound and note of the last failure. */
	std::array<std::string, 3> unsavedNote;
	/** The columns' limits, for the engine. */
	std::atomic<drumcv::Range> limits[drumcv::COLUMNS];
	std::atomic<int> settleMs{SETTLE_MS[0]};
	std::atomic<bool> velocityVaries{false};
	/** See setStrength(). */
	std::atomic<float> strength{1.f};
	/** Of a hit to play, or -1. */
	std::atomic<float> strengthRequested{-1.f};
	std::atomic<bool> hitRequested{false};

	drumcv::Edge input, button;
	drumcv::Player player;
	drumcv::Random random;
	/** Of the last hit. */
	drumcv::Numbers offsets = {};
	float follow = 0.f;
};
