// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real Drum CV module, its presets and its panel, without Rack running.
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include "DrumCvLayout.hpp"
#include "DrumCvModule.hpp"
#include "TextBox.hpp"
#include "check.hpp"

using namespace rack;
using namespace drumcv;
Plugin* pluginInstance = nullptr;
extern Model* modelDrumCv;
typedef DrumCvModule M;

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static M* newModule(int64_t id) {
	auto* m = new M;
	m->id = id;
	m->model = modelDrumCv;
	APP->engine->addModule(m);
	for (engine::Output& output : m->outputs) output.channels = 1;
	return m;
}
static void set(M* m, int param, float value) { APP->engine->setParamValue(m, param, value); }
static float cv(M* m, int column) { return m->outputs[M::CV_OUTPUT + column].getVoltage(); }
static float trigger(M* m) { return m->outputs[M::TRIG_OUTPUT].getVoltage(); }

static void run(M* m, float seconds) {
	engine::Module::ProcessArgs args{48000.f, 1.f / 48000, 0};
	for (int i = 0; i < seconds * 48000; i++) m->process(args);
}
/** Runs until the trigger, and checks that the CVs were steady before it. */
static float secondsToTrigger(M* m) {
	run(m, 1.5f / 48000);
	float first = cv(m, 0);
	for (int i = 2; i < 9600; i++) {
		run(m, 0.5f / 48000);
		CHECK(cv(m, 0) == first);
		if (trigger(m) > 0) return i / 48000.f;
	}
	return -1;
}

/** Presses the trigger button for the next sample. */
static void pressButton(M* m) {
	set(m, M::PLAY_PARAM, 0);
	run(m, 0.5f / 48000);
	set(m, M::PLAY_PARAM, 1);
}
/** Plays a hit with whatever `start` does, checks it, and returns its CVs. */
static Numbers play(M* m, float expectedTrigger, std::function<void()> start) {
	run(m, 0.05f);
	start();
	CHECK(near(secondsToTrigger(m), 0.005f) && near(trigger(m), expectedTrigger));
	Numbers volts;
	for (int c = 0; c < COLUMNS; c++) volts[c] = cv(m, c);
	run(m, 0.05f);
	CHECK(trigger(m) == 0);
	for (int c = 0; c < COLUMNS; c++) CHECK(cv(m, c) == volts[c]); // steady between hits
	return volts;
}
static void setJack(M* m, int input, float volts) {
	m->inputs[input].channels = 1;
	m->inputs[input].voltages[0] = volts;
}
/** A hit at TRIG IN with a velocity. */
static Numbers playJack(M* m, float expectedTrigger, float velocity) {
	Numbers volts = play(m, expectedTrigger, [&]() {
		setJack(m, M::VELOCITY_INPUT, velocity);
		setJack(m, M::TRIG_INPUT, 10);
	});
	setJack(m, M::TRIG_INPUT, 0);
	return volts;
}
static bool nearAll(const Numbers& a, float (*expected)(int)) {
	for (int c = 0; c < COLUMNS; c++)
		if (!near(a[c], expected(c))) return false;
	return true;
}

static void testPlaying() {
	M* m = newModule(1);
	// Saved patches rely on these numbers.
	CHECK(M::VOLTS_PARAM == 0 && M::VELOCITY_PARAM == 10 && M::VARIATION_PARAM == 20 && M::OLD_TRIGGER_PARAMS == 30);
	CHECK(M::MODE_PARAM == 32 && M::PLAY_PARAM == 33 && M::TRIG_INPUT == 0 && M::VELOCITY_INPUT == 1);
	CHECK(M::CV_AMOUNT_PARAM == 34 && M::CV_INPUT == 2 && M::INPUTS_LEN == 12);
	CHECK(M::TRIG_OUTPUT == 0 && M::CV_OUTPUT == 1 && M::OUTPUTS_LEN == 11);

	for (int c = 0; c < COLUMNS; c++) {
		set(m, M::VOLTS_PARAM + c, 2 + c * 0.1f);
		set(m, M::VELOCITY_PARAM + c, -1.5f);
	}
	// What older patches may have there does nothing.
	set(m, M::OLD_TRIGGER_PARAMS, 9);
	set(m, M::OLD_TRIGGER_PARAMS + 1, -3);
	auto knob = [](int c) { return 2 + c * 0.1f; };
	auto hardest = [](int c) { return 0.5f + c * 0.1f; };

	// Opened, it holds the knobs' voltages without a trigger.
	CHECK(m->getMode() == M::VARIATION);
	run(m, 0.1f);
	CHECK(near(cv(m, 0), 2) && near(cv(m, 9), 2.9f) && trigger(m) == 0 && m->lights[M::HIT_LIGHT].getBrightness() == 0);

	// VARIATION: always the knobs alone, whatever the VELOCITY jack says. The touch
	// strip plays the same anywhere, and sets no strength.
	CHECK(nearAll(playJack(m, 5, 0), knob) && nearAll(playJack(m, 5, 5), knob));
	CHECK(nearAll(play(m, 5, [&]() { pressButton(m); }), knob));
	for (float strength : {0.f, 0.4f, 1.f}) {
		CHECK(nearAll(play(m, 5, [&]() { m->playStrength(strength); }), knob));
		m->setStrength(strength);
		CHECK(secondsToTrigger(m) == -1 && m->getStrength() == 1);
	}
	m->setMode(M::VELOCITY);
	CHECK(secondsToTrigger(m) == -1 && m->getStrength() == 1);

	// VELOCITY: the softest is the knob, the hardest has all of the amount added,
	// and the touch strip and the VELOCITY jack agree, both with TRIG IN and the trigger button.
	for (float hardness : {0.f, 0.05f, 0.37f, 0.5f, 0.81f, 1.f}) {
		const float level = 4 + 4 * hardness;
		Numbers fromStrip = play(m, level, [&]() { m->playStrength(hardness); });
		Numbers fromJack = playJack(m, level, 10 * hardness);
		m->setStrength(1 - hardness); // the jack counts, not this
		Numbers fromButton = play(m, level, [&]() { pressButton(m); });
		for (int c = 0; c < COLUMNS; c++)
			CHECK(near(fromStrip[c], 2 + c * 0.1f - 1.5f * hardness) && near(fromJack[c], fromStrip[c]) && near(fromButton[c], fromStrip[c]));
	}
	// Without the VELOCITY jack, the trigger button repeats the strip's last strength, and TRIG
	// IN plays the hardest hit.
	m->inputs[M::VELOCITY_INPUT].channels = 0;
	CHECK(nearAll(play(m, 4, [&]() { m->playStrength(0); }), knob));
	CHECK(nearAll(play(m, 4, [&]() { pressButton(m); }), knob));
	CHECK(nearAll(play(m, 4, [&]() { m->playHit(); }), knob));
	CHECK(nearAll(play(m, 8, [&]() { setJack(m, M::TRIG_INPUT, 10); }), hardest));
	CHECK(secondsToTrigger(m) == -1); // once for each rise
	setJack(m, M::TRIG_INPUT, 0);
	// Setting the strength plays nothing until the next hit. It stays from 0 to 1.
	m->setStrength(0.5f);
	CHECK(secondsToTrigger(m) == -1 && near(cv(m, 0), 0.5f));
	CHECK(near(play(m, 6, [&]() { pressButton(m); })[0], 1.25f));
	m->setStrength(-1);
	CHECK(m->getStrength() == 0);
	m->setStrength(2);
	CHECK(m->getStrength() == 1 && nearAll(play(m, 8, [&]() { m->playHit(); }), hardest));

	// A velocity that comes half a millisecond late still counts, and the trigger
	// waits for it. Later changes don't.
	setJack(m, M::VELOCITY_INPUT, 0);
	run(m, 0.05f);
	setJack(m, M::TRIG_INPUT, 10);
	run(m, 0.0005f);
	setJack(m, M::VELOCITY_INPUT, 10);
	CHECK(near(secondsToTrigger(m), 0.005f) && near(cv(m, 0), 0.5f) && near(trigger(m), 8));
	setJack(m, M::VELOCITY_INPUT, 3);
	run(m, 0.05f);
	CHECK(near(cv(m, 0), 0.5f) && trigger(m) == 0);
	setJack(m, M::TRIG_INPUT, 0);

	// Switching modes loses nothing, and is undone.
	Settings before = m->getSettings();
	for (M::Mode mode : {M::VARIATION, M::VELOCITY, M::VARIATION}) m->setMode(mode);
	CHECK(m->getSettings() == before);
	APP->history->undo();
	m->inputs[M::VELOCITY_INPUT].channels = 0;
	CHECK(m->getMode() == M::VELOCITY && nearAll(play(m, 4, [&]() { m->playStrength(0); }), knob));

	// After the softest hit, a turned knob is heard as it is.
	set(m, M::VOLTS_PARAM, 3);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3));
	set(m, M::VOLTS_PARAM, 2);
	CHECK(nearAll(play(m, 8, [&]() { m->playStrength(1); }), hardest));
	m->setMode(M::VARIATION);

	// A turned knob is heard at once, at the last hit's strength, without a trigger.
	set(m, M::VOLTS_PARAM, 4.5f);
	CHECK(secondsToTrigger(m) == -1 && near(cv(m, 0), 3) && near(cv(m, 1), 0.6f));
	CHECK(near(play(m, 5, [&]() { pressButton(m); })[0], 4.5f));

	for (int ms : M::SETTLE_MS) {
		m->setSettleMs(ms);
		pressButton(m);
		CHECK(near(secondsToTrigger(m), ms / 1000.f));
		run(m, 0.05f);
	}
	m->setSettleMs(5);

	// Bypassed: 0 V, and no hit is saved up.
	APP->engine->bypassModule(m, true);
	m->playStrength(1);
	engine::Module::ProcessArgs args{48000.f, 1.f / 48000, 0};
	m->processBypass(args);
	CHECK(cv(m, 0) == 0 && trigger(m) == 0);
	APP->engine->bypassModule(m, false);
	CHECK(secondsToTrigger(m) == -1 && near(cv(m, 0), 4.5f));

	// From the hit to the end of its trigger, a turned knob waits.
	pressButton(m);
	run(m, 0.003f);
	set(m, M::VOLTS_PARAM, 4);
	CHECK(near(secondsToTrigger(m), 0.002f) && near(cv(m, 0), 4.5f));
	run(m, 0.009f);
	CHECK(near(cv(m, 0), 4.5f) && trigger(m) == 5);
	run(m, 0.002f);
	CHECK(near(cv(m, 0), 4) && trigger(m) == 0);

	// Bypassed and back, it has the knob as it is now.
	m->processBypass(args);
	set(m, M::VOLTS_PARAM, 3.5f);
	m->processBypass(args);
	CHECK(cv(m, 0) == 0);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3.5f));

	// A ring waits for the next hit, also when a knob is turned.
	m->setMode(M::VELOCITY);
	set(m, M::VELOCITY_PARAM, -1);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3.5f));
	CHECK(near(play(m, 8, [&]() { m->playStrength(1); })[0], 2.5f));
	set(m, M::VELOCITY_PARAM, -2);
	set(m, M::VOLTS_PARAM, 4);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3));
	m->setMode(M::VARIATION);
	play(m, 5, [&]() { pressButton(m); });

	// An unused CV sends 0 V at once.
	m->setUsed(0, false);
	run(m, 0.001f);
	CHECK(cv(m, 0) == 0 && near(cv(m, 1), 2.1f));
}

static void testVariation() {
	M *m = newModule(2), *twin = newModule(3);
	for (M* each : {m, twin}) {
		each->seed(5);
		set(each, M::VOLTS_PARAM, 2);
		set(each, M::VARIATION_PARAM, 0.5f);
		set(each, M::VELOCITY_PARAM, 1);
		set(each, M::VOLTS_PARAM + 1, 3);
		each->setVariesInVelocity(true);
	}
	for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
		float center = mode == M::VELOCITY ? 3 : 2, last = -1;
		auto start = [&](M* each) {
			if (mode == M::VELOCITY) each->playStrength(1);
			else pressButton(each);
		};
		for (M* each : {m, twin}) each->setMode(mode);
		for (int i = 0; i < 20; i++) {
			// play() checks that nothing changes until the next hit.
			Numbers volts = play(m, mode == M::VELOCITY ? 8 : 5, [&]() { start(m); });
			CHECK(std::fabs(volts[0] - center) <= 0.5001f && volts[0] != last && volts[1] == 3);
			CHECK(volts == play(twin, mode == M::VELOCITY ? 8 : 5, [&]() { start(twin); })); // the same seed
			last = volts[0];
		}
		// A turned knob keeps the last hit's variation.
		for (M* each : {m, twin}) {
			set(each, M::VOLTS_PARAM, 2.5f);
			run(each, 0.001f);
			CHECK(near(cv(each, 0), last + 0.5f));
			set(each, M::VOLTS_PARAM, 2);
		}
	}
}

/** Unless the option is on, VELOCITY leaves the variation out. VARIATION never does. */
static void testVelocityWithoutVariation() {
	M* m = newModule(10);
	CHECK(!m->variesInVelocity());
	set(m, M::VOLTS_PARAM, 2);
	set(m, M::VARIATION_PARAM, 0.5f);
	set(m, M::VELOCITY_PARAM, 1);
	auto strength = [&](float hardness) { return play(m, triggerFor(hardness), [&]() { m->playStrength(hardness); })[0]; };
	auto button = [&]() { m->setStrength(1); return play(m, m->getMode() == M::VELOCITY ? 8 : 5, [&]() { pressButton(m); })[0]; };
	auto differs = [](std::function<float()> hit) {
		float first = hit();
		return hit() != first || hit() != first;
	};
	for (bool varies : {false, true, false}) {
		m->setVariesInVelocity(varies);
		m->setMode(M::VELOCITY);
		m->inputs[M::VELOCITY_INPUT].channels = 0;
		for (float hardness : {0.f, 0.3f, 1.f}) CHECK(varies || near(strength(hardness), 2 + hardness));
		CHECK(differs([&]() { return strength(0.4f); }) == varies && differs(button) == varies);
		CHECK(varies || near(playJack(m, 4, 0)[0], 2) && near(playJack(m, 8, 10)[0], 3));
		CHECK(differs([&]() { return playJack(m, 5.6f, 4)[0]; }) == varies);
		m->setMode(M::VARIATION);
		CHECK(differs(button));
	}
}

static void testEditing() {
	M* m = newModule(4);
	history::State* history = APP->history;

	// Ranges: everything keeps its voltage as far as it can.
	set(m, M::VOLTS_PARAM, 4);
	set(m, M::VELOCITY_PARAM, -4);
	set(m, M::VARIATION_PARAM, 2);
	m->setRange(0, Range(1, 3.5f));
	set(m, M::VOLTS_PARAM + 5, 2.5f); // changed by something without undo
	engine::ParamQuantity *knob = m->paramQuantities[M::VOLTS_PARAM], *velocity = m->paramQuantities[M::VELOCITY_PARAM], *variation = m->paramQuantities[M::VARIATION_PARAM];
	Settings s = m->getSettings();
	CHECK(s.volts[0] == 3.5f && s.velocity[0] == -2.5f && s.variation[0] == 1.25f);
	CHECK(knob->getMinValue() == 1 && knob->getMaxValue() == 3.5f && knob->getDefaultValue() == 1);
	CHECK(velocity->getMinValue() == -2.5f && velocity->getMaxValue() == 2.5f && variation->getMinValue() == 0 && variation->getMaxValue() == 1.25f);
	velocity->setValue(-9);
	variation->setValue(-9);
	CHECK(m->getSettings().velocity[0] == -2.5f && m->getSettings().variation[0] == 0);
	history->undo();
	s = m->getSettings();
	CHECK(s.volts[0] == 4 && s.velocity[0] == -4 && s.variation[0] == 2 && s.volts[5] == 2.5f && m->getColumn(0).range == Range(0, 5) && knob->getMinValue() == 0);
	m->setRange(0, Range(5, 0));
	m->setRange(0, Range(-11, 0));
	CHECK(m->getColumn(0).range == Range(0, 5));
	m->setRange(0, Range(-5, 5));
	knob->setValue(-9);
	CHECK(m->getSettings().volts[0] == -5 && knob->getDefaultValue() == 0);

	// Names: at most 8 characters, whole ones, and shown by Rack too.
	m->editText(M::LABEL_TEXT, "TÖNEÜÄÖß and more");
	CHECK(m->getText(M::LABEL_TEXT) == "TÖNEÜÄÖß" && m->getColumn(0).label == "TÖNEÜÄÖß");
	CHECK(knob->name == "TÖNEÜÄÖß" && velocity->name == "TÖNEÜÄÖß velocity amount" && variation->name == "TÖNEÜÄÖß drift amount");
	history->undo();
	CHECK(m->getColumn(0).label == "CV 1" && m->outputInfos[M::CV_OUTPUT]->name == "1: CV 1");
}

static void testReset() {
	M* m = newModule(9);
	const ModulePreset perc = *Library::load().findModule("SSF Entity Metalloid");
	m->loadModule(perc);
	const Settings before = m->getSettings();
	CHECK(before.velocity != Numbers{} && before.variation != Numbers{});
	for (M::Mode shown : {M::VARIATION, M::VELOCITY})
		for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
			m->setMode(shown);
			CHECK(m->hasAmounts(mode));
			m->resetAmounts(mode);
			CHECK(!m->hasAmounts(mode));
			Settings expected = before;
			(mode == M::VARIATION ? expected.variation : expected.velocity) = {};
			CHECK(m->getSettings() == expected && m->getMode() == shown && m->soundName() == perc.sounds[0].name);
			m->resetAmounts(mode); // nothing left to do, and nothing to undo
			APP->history->undo();
			CHECK(m->getSettings() == before);
		}
}

static void testCvInputs() {
	M* m = newModule(11);
	for (int c = 0; c < COLUMNS; c++) {
		set(m, M::VOLTS_PARAM + c, 2);
		set(m, M::VELOCITY_PARAM + c, 1);
		set(m, M::VARIATION_PARAM + c, 0.5f);
	}
	const Settings before = m->getSettings();
	auto now = [&](int c) {
		run(m, 0.001f);
		return cv(m, c);
	};
	auto hit = [&]() { return play(m, m->getMode() == M::VELOCITY ? 8 : 5, [&]() { pressButton(m); }); };
	m->setMode(M::VELOCITY);
	CHECK(near(hit()[0], 3)); // the hardest

	// A cable alone turns off the velocity, also what the last hit added, and nothing more.
	setJack(m, M::CV_INPUT, 2);
	CHECK(near(now(0), 2) && near(cv(m, 1), 3) && near(hit()[0], 2));
	// The input times its amount is added at once.
	set(m, M::CV_AMOUNT_PARAM, 1);
	CHECK(near(now(0), 4) && near(cv(m, 1), 3));
	set(m, M::CV_AMOUNT_PARAM, -0.5f);
	CHECK(near(now(0), 1) && near(hit()[0], 1) && near(hit()[1], 3));
	// Within the range, and nothing from an unused CV.
	setJack(m, M::CV_INPUT, 10);
	CHECK(now(0) == 0);
	set(m, M::CV_AMOUNT_PARAM, 1);
	CHECK(now(0) == 5);
	m->setUsed(0, false);
	CHECK(now(0) == 0);
	APP->history->undo();
	// In VARIATION, no variation.
	setJack(m, M::CV_INPUT, 1);
	m->setMode(M::VARIATION);
	for (int i = 0; i < 5; i++) {
		Numbers volts = hit();
		CHECK(near(volts[0], 3) && std::fabs(volts[1] - 2) <= 0.5001f);
	}

	// One sample late still counts, without a longer wait. Later, it is steady until
	// the trigger ends.
	pressButton(m);
	run(m, 1.f / 48000);
	setJack(m, M::CV_INPUT, 2);
	run(m, 1.f / 48000);
	CHECK(near(cv(m, 0), 4));
	run(m, 0.002f);
	setJack(m, M::CV_INPUT, 0);
	CHECK(near(secondsToTrigger(m), 0.003f) && near(cv(m, 0), 4));
	run(m, 0.02f);
	CHECK(near(cv(m, 0), 2) && trigger(m) == 0);

	// A CV that always moves doesn't hold back the trigger of fast repeats.
	engine::Module::ProcessArgs args{48000.f, 1.f / 48000, 0};
	int pulses = 0;
	bool was = false;
	for (int i = 0; i < 48000; i++) {
		setJack(m, M::CV_INPUT, std::sin(i * 0.01f));
		setJack(m, M::TRIG_INPUT, i % 96 < 48 ? 10 : 0);
		m->process(args);
		bool is = trigger(m) > 0;
		pulses += is && !was;
		was = is;
	}
	CHECK(pulses > 100);
	setJack(m, M::TRIG_INPUT, 0);
	run(m, 0.05f);

	// A new sound leaves the amount alone, and a patch keeps it.
	set(m, M::CV_AMOUNT_PARAM, -0.5f);
	json_t* saved = m->toJson();
	const Program p = m->getProgram();
	m->loadModule(*Library::load().findModule("SSF Entity Metalloid"));
	CHECK(m->getCvAmounts()[0] == -0.5f);
	APP->history->undo();
	CHECK(m->getProgram().cvAmounts == p.cvAmounts && m->getSettings() == before);
	M* copy = newModule(12);
	copy->fromJson(saved);
	CHECK(copy->getCvAmounts()[0] == -0.5f && copy->getSettings() == before);

	// Resetting the ring of a patched CV leaves its paused amounts.
	m->setMode(M::VELOCITY);
	m->resetRing(0);
	CHECK(m->getCvAmounts()[0] == 0 && m->getSettings() == before);
	APP->history->undo();
	CHECK(m->getCvAmounts()[0] == -0.5f && m->getSettings() == before);

	// Without the cable everything is back.
	m->inputs[M::CV_INPUT].channels = 0;
	CHECK(near(hit()[0], 3) && m->getSettings() == before);
	CHECK(m->inputInfos[M::CV_INPUT]->name == "CV 1 CV" && m->paramQuantities[M::CV_AMOUNT_PARAM]->name == "CV 1 CV amount");
	copy->onReset(engine::Module::ResetEvent());
	CHECK(copy->getCvAmounts() == Numbers{});
}

static void testFactory() {
	Library library = Library::load();
	CHECK(library.problems.empty() && library.modules.size() == 11);
	const std::vector<std::string> steady = {"PITCH", "V/OCT", "MODE", "RANGE", "S/L/M", "G/I/H", "B/A/T", "A-PROG", "B-PROG", "MODEL", "GAIN", "N-VCA", "A-VCA", "B-VCA", "DELAY", "LEVEL", "VELOCITY", "PRESET"};
	for (const ModulePreset& preset : library.modules) {
		CHECK(preset.factory && !preset.sounds.empty());
		for (const Column& column : preset.columns)
			CHECK(column.range.isValid() && string::UTF8Length(column.label) <= LABEL_LENGTH && column.used == !column.label.empty());
		for (const SoundPreset& sound : preset.sounds) {
			CHECK(sound.factory && !sound.name.empty() && !sound.note.empty() && preset.findSound(sound.name) == &sound);
			const Settings& s = sound.settings;
			Settings held = s;
			clampSettings(held, preset.columns);
			CHECK(held == s);
			for (int c = 0; c < COLUMNS; c++) {
				const Column& column = preset.columns[c];
				// The hardest hit is inside the range as well.
				CHECK(near(column.range.clamp(s.volts[c] + s.velocity[c]), s.volts[c] + s.velocity[c]));
				CHECK(s.variation[c] == 0 || near(s.variation[c], column.range.size() / 100));
				if (!column.used || std::count(steady.begin(), steady.end(), column.label)) CHECK(s.variation[c] == 0);
				// A steady voltage here would hold the drum's VCA open.
				if (column.label.find("VCA") != std::string::npos) CHECK(s.volts[c] == 0 && s.velocity[c] == 0);
			}
		}
	}
	const std::vector<std::string> biaSounds = {"Snare", "Kick", "Tom", "Simple Snare", "Clap", "Closed Hat", "Open Hat", "Cymbal"};
	for (const char* name : {"Basimilus Iteritas Alter", "Basimilus Iteritas Alia"}) {
		std::vector<std::string> names;
		for (const SoundPreset& sound : library.findModule(name)->sounds) names.push_back(sound.name);
		CHECK(names == biaSounds);
	}
	const ModulePreset* bia = library.findModule("Basimilus Iteritas Alter");
	CHECK(bia && bia->columns[0].label == "PITCH" && bia->columns[0].range == Range(0, 8) && !bia->columns[9].used);
	CHECK(bia->sounds[0].settings.volts[1] == 1.8f && bia->sounds[0].settings.velocity[1] == 0.6f && bia->sounds[0].settings.variation[1] == 0.05f);
}

static void testLoading() {
	M* m = newModule(5);
	Library library = Library::load();
	const ModulePreset& perc = *library.findModule("SSF Entity Ultra-Perc");
	set(m, M::VOLTS_PARAM, 4);
	m->editText(M::NOTE_TEXT, "mine");

	m->loadModule(perc);
	CHECK(m->moduleName() == perc.name && m->soundName() == "Snare" && m->getSettings() == perc.sounds[0].settings);
	CHECK(m->getColumn(0).label == "V/OCT" && m->getColumn(0).range == Range(-5, 5) && m->getText(M::NOTE_TEXT).substr(0, 10) == "Detune MID");
	CHECK(m->getMode() == M::VARIATION); // though the sound has velocity amounts
	APP->history->undo();
	CHECK(m->moduleName().empty() && m->getColumn(0).label == "CV 1" && m->getSettings().volts[0] == 4 && m->getText(M::NOTE_TEXT) == "mine");
	APP->history->redo();
	CHECK(m->soundName() == "Snare" && m->getSettings() == perc.sounds[0].settings);

	set(m, M::VOLTS_PARAM + 2, 9);
	m->setMode(M::VELOCITY);
	m->loadSound(perc.sounds[0]);
	CHECK(m->getSettings().volts[2] == 3 && m->getMode() == M::VELOCITY);
	APP->history->undo();
	CHECK(m->getSettings().volts[2] == 9);

	// A module without sounds leaves the knobs, within its ranges.
	set(m, M::VOLTS_PARAM, -4);
	ModulePreset bare;
	bare.name = "Bare";
	bare.columns = defaultColumns();
	m->loadModule(bare);
	CHECK(m->soundName().empty() && m->getText(M::NOTE_TEXT).empty() && m->getSettings().volts[2] == 5 && m->getSettings().volts[0] == 0);
}

static void testSaving() {
	M* m = newModule(6);
	Library library = Library::load();
	m->loadModule(*library.findModule("SSF Entity Metalloid"));
	m->setRange(1, Range(-10, 10));
	set(m, M::VOLTS_PARAM + 1, -7.25f);
	set(m, M::VELOCITY_PARAM + 1, 16.5f);
	set(m, M::VARIATION_PARAM + 1, 0.75f);
	m->setMode(M::VELOCITY);
	m->setSettleMs(20);
	m->setVariesInVelocity(true);
	m->editText(M::LABEL_TEXT + 3, "MINE");
	json_t* saved = m->toJson();

	M* copy = newModule(7);
	copy->fromJson(saved);
	Program a = m->getProgram(), b = copy->getProgram();
	CHECK(a.settings == b.settings && a.module == b.module && a.sound == b.sound && a.note == b.note);
	for (int c = 0; c < COLUMNS; c++) {
		const Column &x = a.columns[c], &y = b.columns[c];
		CHECK(x.label == y.label && x.range == y.range && x.used == y.used);
	}
	CHECK(copy->getSettings().volts[1] == -7.25f && copy->getSettings().velocity[1] == 16.5f && copy->getSettings().variation[1] == 0.75f);
	CHECK(copy->getMode() == M::VELOCITY && copy->getSettleMs() == 20 && copy->variesInVelocity() && copy->getText(M::LABEL_TEXT + 3) == "MINE");
	// It opens on the knobs' voltages, without the variation or velocity, in both modes.
	run(copy, 0.1f);
	CHECK(near(cv(copy, 1), -7.25f) && trigger(copy) == 0);
	m->setMode(M::VARIATION);
	M* varying = newModule(99);
	varying->fromJson(m->toJson());
	run(varying, 0.1f);
	CHECK(varying->getMode() == M::VARIATION && near(cv(varying, 1), -7.25f) && trigger(varying) == 0);
	m->setMode(M::VELOCITY);

	// Nonsense is ignored.
	json_t* bad = json_loads("{\"columns\": [{\"label\": 3}], \"module\": 5, \"note\": [], \"settleMs\": 7}", 0, NULL);
	copy->dataFromJson(bad);
	CHECK(copy->moduleName() == a.module && copy->getColumn(1).range.high == 10 && copy->getSettleMs() == 20);
	CHECK(!copy->variesInVelocity()); // as in a patch from before the option
	copy->setVariesInVelocity(true);

	copy->onReset(engine::Module::ResetEvent());
	CHECK(copy->moduleName().empty() && copy->getColumn(1).label == "CV 2" && copy->getColumn(9).used && copy->getSettleMs() == 5 && !copy->variesInVelocity());
	CHECK(copy->getSettings() == Settings() && copy->getMode() == M::VARIATION && copy->getText(M::NOTE_TEXT).empty());
}

static void write(const std::string& name, const std::string& text) {
	system::createDirectories(Library::userFolder());
	std::ofstream(Library::userFolder() + "/" + name) << text;
}
static std::string read(const std::string& path) {
	std::ifstream file(path);
	return std::string(std::istreambuf_iterator<char>(file), {});
}

static void testUserPresets() {
	const std::string PERC = "SSF Entity Ultra-Perc";
	Program p;
	p.module = PERC;
	p.note = "note \"one\"";
	p.settings.volts[4] = -1.5f;
	p.settings.velocity[4] = 0.92f;
	p.settings.variation[4] = 0.05f;

	// Never over the factory's.
	std::string factoryFile = Library::factoryFolder() + "/ssf_entity_ultra_perc.json", before = read(factoryFile);
	CHECK(!before.empty());
	CHECK(saveModule(PERC, p.columns, true) == SaveResult::IS_FACTORY && saveSound("Snare", p, true) == SaveResult::IS_FACTORY);
	CHECK(saveModule("", p.columns, true) == SaveResult::NO_NAME && saveSound("", p, true) == SaveResult::NO_NAME);

	// My sound for a factory module goes in my folder, after the factory's.
	CHECK(saveSound("Rim", p, false) == SaveResult::SAVED && read(factoryFile) == before);
	Library library = Library::load();
	const ModulePreset* perc = library.findModule(PERC);
	CHECK(library.modules.size() == 11 && perc->factory && perc->sounds.size() == 2 && perc->sounds[0].factory && !perc->sounds[1].factory);
	CHECK(perc->sounds[1].note == p.note && perc->sounds[1].settings == p.settings && perc->columns[0].label == "V/OCT");
	// Again: only when told to replace.
	p.settings.volts[4] = 2;
	CHECK(saveSound("Rim", p, false) == SaveResult::EXISTS && Library::load().findModule(PERC)->findSound("Rim")->settings.volts[4] == -1.5f);
	CHECK(saveSound("Rim", p, true) == SaveResult::SAVED);
	library = Library::load();
	CHECK(library.findModule(PERC)->sounds.size() == 2 && library.findModule(PERC)->findSound("Rim")->settings.volts[4] == 2);

	// My own module. Replacing it keeps its sounds.
	Columns columns = defaultColumns();
	columns[0].label = "PITCH";
	columns[9].used = false;
	CHECK(saveModule("My Drum", columns, false) == SaveResult::SAVED && saveModule("My Drum", columns, false) == SaveResult::EXISTS);
	p.module = "My Drum";
	CHECK(saveSound("Tom", p, false) == SaveResult::SAVED);
	columns[0].range.low = -3;
	CHECK(saveModule("My Drum", columns, true) == SaveResult::SAVED);
	library = Library::load();
	const ModulePreset* mine = library.findModule("My Drum");
	CHECK(mine && !mine->factory && mine->columns[0].range.low == -3 && !mine->columns[9].used && mine->sounds.size() == 1);
	// Another name that would make the same file name gets its own file.
	CHECK(saveModule("my drum", columns, false) == SaveResult::SAVED && Library::load().findModule("My Drum") && Library::load().findModule("my drum"));
	// A sound of a module that isn't on this computer brings the module along.
	p.module = "From Elsewhere";
	CHECK(saveSound("Clap", p, false) == SaveResult::SAVED && Library::load().findModule("From Elsewhere")->sounds.size() == 1);
	CHECK(Library::load().problems.empty());

	// The trigger's height, in files from before version 2.5.5, does no harm.
	write("old.json", "{\"module\": \"Old\", \"columns\": [], \"sounds\": [{\"name\": \"x\", \"knobs\": [1], \"trigger\": 8, \"triggerVelocity\": 2}]}");
	CHECK(Library::load().problems.empty() && Library::load().findModule("Old")->sounds[0].settings.volts[0] == 1);

	// Broken files are listed, the rest still loads, and saving doesn't touch them.
	size_t good = Library::load().modules.size();
	write("broken.json", "{\"module\": \"Broken\", ");
	write("empty.json", "");
	write("list.json", "[1, 2]");
	write("range.json", "{\"module\": \"R\", \"columns\": [{\"label\": \"A\", \"low\": 5, \"high\": 0}]}");
	write("sound.json", "{\"module\": \"S\", \"columns\": [], \"sounds\": [{\"name\": \"x\", \"knobs\": [1, \"a\"]}]}");
	write("eleven.json", "{\"module\": \"S\", \"columns\": [], \"sounds\": [{\"name\": \"x\", \"knobs\": [0,0,0,0,0,0,0,0,0,0,0]}]}");
	write("orphan.json", "{\"module\": \"Nobody\", \"sounds\": []}");
	write("notes.txt", "not a preset");
	library = Library::load();
	CHECK(library.modules.size() == good && library.problems.size() == 7);
	CHECK(saveModule("Broken", columns, false) == SaveResult::SAVED);
	CHECK(read(Library::userFolder() + "/broken.json") == "{\"module\": \"Broken\", " && Library::load().findModule("Broken"));

	// No folder at all, or one that can't be made.
	std::string folder = asset::userDir;
	asset::userDir = folder + "/nowhere";
	CHECK(Library::load().modules.size() == 11);
	std::ofstream(folder + "/file") << "x";
	asset::userDir = folder + "/file";
	CHECK(Library::load().modules.size() == 11 && saveModule("X", columns, false) == SaveResult::FAILED);
	asset::userDir = folder;
}

/** Cmd-click on a knob or a ring resets the amount that shows in
its column. Cmd-drag still turns the knob. */
static void testCommandClick(M* m, app::ModuleWidget* widget) {
	m->loadModule(*Library::load().findModule("SSF Entity Metalloid"));
	for (int c = 0; c < COLUMNS; c++) {
		set(m, M::VELOCITY_PARAM + c, 0.5f);
		set(m, M::VARIATION_PARAM + c, 0.25f);
	}
	const Settings before = m->getSettings();
	// Rack's knobs ask the window for the keys held. GLFW hasn't started here, so it
	// says none without looking at the window, which only has to be there.
	alignas(window::Window) static char emptyWindow[sizeof(window::Window)] = {};
	APP->window = reinterpret_cast<window::Window*>(emptyWindow);
	APP->window->win = reinterpret_cast<GLFWwindow*>(emptyWindow);
	settings::allowCursorLock = false;
	widget::EventContext context;
	// Presses at a place in the panel and drags the mouse, as Rack does it.
	auto drag = [&](math::Vec pos, int mods, std::vector<math::Vec> moves) {
		widget::Widget::ButtonEvent press;
		context = widget::EventContext();
		press.context = &context;
		press.pos = pos;
		press.button = GLFW_MOUSE_BUTTON_LEFT;
		press.action = GLFW_PRESS;
		press.mods = mods;
		widget->Widget::onButton(press);
		widget::Widget* target = context.target;
		CHECK(target);
		widget::Widget::DragStartEvent start;
		start.context = &context;
		start.button = GLFW_MOUSE_BUTTON_LEFT;
		target->onDragStart(start);
		for (math::Vec delta : moves) {
			widget::Widget::DragMoveEvent move;
			move.context = &context;
			move.button = GLFW_MOUSE_BUTTON_LEFT;
			move.mouseDelta = delta;
			target->onDragMove(move);
		}
		widget::Widget::DragEndEvent end;
		end.context = &context;
		end.button = GLFW_MOUSE_BUTTON_LEFT;
		target->onDragEnd(end);
		return target;
	};
	const math::Vec STILL(0, 0), ONE(1, 1), FAR(0, -40), RING(17.4f, 0);

	for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
		m->setMode(mode);
		widget->step();
		for (int c = 0; c < COLUMNS; c++)
			for (math::Vec offset : {STILL, RING}) {
				math::Vec pos = widget->getParam(M::VOLTS_PARAM + c)->box.getCenter().plus(offset);
				Settings expected = before;
				(mode == M::VARIATION ? expected.variation : expected.velocity)[c] = 0;
				drag(pos, RACK_MOD_CTRL, {STILL, ONE, STILL});
				CHECK(m->getSettings() == expected);
				int steps = APP->history->actionIndex;
				drag(pos, RACK_MOD_CTRL, {}); // nothing left to reset, and nothing to undo
				CHECK(m->getSettings() == expected && APP->history->actionIndex == steps);
				APP->history->undo();
				CHECK(m->getSettings() == before);
				// Not with another key as well.
				drag(pos, RACK_MOD_CTRL | GLFW_MOD_SHIFT, {});
				CHECK(m->getSettings() == before);
			}

		// Cmd-drag turns the knob or the ring, and resets nothing.
		for (math::Vec offset : {STILL, RING}) {
			auto* control = static_cast<app::ParamWidget*>(drag(widget->getParam(M::VOLTS_PARAM + 1)->box.getCenter().plus(offset), RACK_MOD_CTRL, {ONE, FAR, FAR}));
			Settings after = m->getSettings();
			float &amount = (mode == M::VARIATION ? after.variation : after.velocity)[1], amountBefore = (mode == M::VARIATION ? before.variation : before.velocity)[1];
			float& changed = offset.x == 0 ? after.volts[1] : amount;
			const float was = offset.x == 0 ? before.volts[1] : amountBefore;
			CHECK(control && changed > was);
			changed = was;
			CHECK(after == before);
			APP->history->undo();
			CHECK(m->getSettings() == before);
		}
	}

	// With a cable in a CV's input, the ring turns both ways from zero, and Cmd-click on
	// it or its knob takes it back there. Nothing else moves.
	m->inputs[M::CV_INPUT + 1].channels = 1;
	for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
		m->setMode(mode);
		widget->step();
		const math::Vec center = widget->getParam(M::VOLTS_PARAM + 1)->box.getCenter();
		CHECK(m->getCvAmounts()[1] == 0);
		for (float direction : {-1.f, 1.f})
			for (math::Vec offset : {STILL, RING}) {
				drag(center.plus(RING), 0, {math::Vec(0, 40 * direction)});
				const float amount = m->getCvAmounts()[1];
				CHECK(direction < 0 ? amount > 0 : amount < 0);
				drag(center.plus(offset), RACK_MOD_CTRL, {ONE});
				CHECK(m->getCvAmounts()[1] == 0);
				int steps = APP->history->actionIndex;
				drag(center.plus(offset), RACK_MOD_CTRL, {ONE});
				CHECK(APP->history->actionIndex == steps);
				APP->history->undo();
				CHECK(m->getCvAmounts()[1] == amount);
				set(m, M::CV_AMOUNT_PARAM + 1, 0);
				CHECK(m->getSettings() == before);
			}
	}
	m->inputs[M::CV_INPUT + 1].channels = 0;
	widget->step();

	// A double-click still sets the knob to its default, but not with Cmd.
	auto* knob = widget->getParam(M::VOLTS_PARAM + 1);
	for (int mods : {RACK_MOD_CTRL, 0}) {
		set(m, M::VOLTS_PARAM + 1, 3);
		widget::Widget::ButtonEvent press;
		press.context = &context;
		press.pos = knob->box.size.div(2);
		press.button = GLFW_MOUSE_BUTTON_LEFT;
		press.action = GLFW_PRESS;
		press.mods = mods;
		knob->onButton(press);
		knob->onDoubleClick(widget::Widget::DoubleClickEvent());
		CHECK((m->getSettings().volts[1] == 3) == (mods != 0));
	}
	APP->window = nullptr;
}

/** Space plays a hit as the trigger button does, with the mouse anywhere over the
module. The keys go through Rack's own dispatch. */
static void testSpace(M* m, app::ModuleWidget* widget) {
	m->setMode(M::VELOCITY);
	m->inputs[M::VELOCITY_INPUT].channels = 0;
	const Settings before = m->getSettings();
	const int undoSteps = APP->history->actionIndex;
	run(m, 0.05f);
	widget::Widget root; // stands for the rack
	root.addChild(widget);
	APP->event->rootWidget = &root;
	const math::Vec KNOB = widget->getParam(M::VOLTS_PARAM)->box.getCenter(), RING = KNOB.plus(math::Vec(17.4f, 0));
	const math::Vec BUTTON = widget->getParam(M::PLAY_PARAM)->box.getCenter(), EMPTY(5, 375), OUTSIDE(500, 100);
	/** Returns whether the key was taken. */
	auto key = [&](math::Vec pos, int action, int mods = 0) { return APP->event->handleKey(pos, GLFW_KEY_SPACE, 0, action, mods); };
	auto plays = [&]() { return secondsToTrigger(m) > 0; };

	for (math::Vec pos : {KNOB, RING, BUTTON, EMPTY}) {
		CHECK(key(pos, GLFW_PRESS) && m->params[M::PLAY_PARAM].getValue() == 0);
		CHECK(near(secondsToTrigger(m), 0.005f) && near(trigger(m), 8)); // the hardest hit
		run(m, 0.05f);
		// Held down it repeats, which plays nothing more, but goes nowhere else either.
		CHECK(key(pos, GLFW_REPEAT) && !plays());
		key(pos, GLFW_RELEASE);
		CHECK(!plays());
		for (int mods : {GLFW_MOD_SHIFT, GLFW_MOD_CONTROL, GLFW_MOD_ALT, GLFW_MOD_SUPER})
			CHECK(!key(pos, GLFW_PRESS, mods) && !plays());
		CHECK(key(pos, GLFW_PRESS, GLFW_MOD_CAPS_LOCK) && plays());
		run(m, 0.05f);
	}
	CHECK(!key(OUTSIDE, GLFW_PRESS) && !plays());

	// A press while bypassed isn't saved up.
	key(EMPTY, GLFW_PRESS);
	m->processBypass(engine::Module::ProcessArgs{48000.f, 1.f / 48000, 0});
	CHECK(!plays());
	CHECK(m->getSettings() == before && APP->history->actionIndex == undoSteps);

	// While a label or the note is edited, it types.
	int fields = 0;
	for (widget::Widget* child : widget->children)
		if (auto* field = dynamic_cast<ui::TextField*>(child)) {
			fields++;
			field->setText("a");
			field->cursor = field->selection = 1;
			APP->event->setSelectedWidget(field);
			CHECK(key(EMPTY, GLFW_PRESS) && APP->event->handleText(EMPTY, ' ') && field->text == "a ");
			CHECK(key(EMPTY, GLFW_REPEAT) && !plays());
			APP->event->setSelectedWidget(NULL);
			CHECK(key(EMPTY, GLFW_PRESS) && plays() && field->text == "a ");
			run(m, 0.05f);
		}
	CHECK(fields == COLUMNS + 1);
	APP->event->rootWidget = NULL;
	root.removeChild(widget);
}

/** A press on the touch strip plays a hit, harder toward the right. Dragging then sets the
strength without playing. Neither is an undo step. */
static void testStrip(M* m, app::ModuleWidget* widget) {
	const drumcvlayout::Rect strip = drumcvlayout::STRENGTH_STRIP;
	const float middle = strip.x + strip.w / 2, right = strip.x + strip.w, y = strip.y + strip.h / 2;
	CHECK(drumcvlayout::strengthAt(strip.x) == 0 && near(drumcvlayout::strengthAt(middle), 0.5f) && drumcvlayout::strengthAt(right) == 1);
	const int undoSteps = APP->history->actionIndex;
	auto press = [&](float x, float y, int button = GLFW_MOUSE_BUTTON_LEFT) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(x, y);
		e.button = button;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		return context.target;
	};
	m->inputs[M::VELOCITY_INPUT].channels = 0;
	m->setMode(M::VARIATION);
	for (float x : {strip.x + 1, middle, right - 1}) {
		play(m, 5, [&]() { press(x, y)->onDragMove(widget::Widget::DragMoveEvent()); });
		CHECK(m->getStrength() == 1);
	}
	m->setMode(M::VELOCITY);
	for (float x : {strip.x + 1, strip.x + 60, middle, right - 1})
		for (float inside : {-7.f, 0.f, 7.f}) {
			const float strength = drumcvlayout::strengthAt(x);
			play(m, triggerFor(strength), [&]() { press(x, y + inside); });
			CHECK(near(m->getStrength(), strength));
			play(m, triggerFor(strength), [&]() { m->playHit(); });
		}
	// Above and below it, and with the right button, nothing plays.
	press(middle, strip.y - 2);
	press(middle, strip.y + strip.h + 2);
	press(middle, y, GLFW_MOUSE_BUTTON_RIGHT);
	CHECK(secondsToTrigger(m) == -1 && m->getStrength() == 1);

	widget::Widget* target = nullptr;
	play(m, 6, [&]() { target = press(middle, y); });
	auto drag = [&](float distance) {
		widget::Widget::DragMoveEvent e;
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.mouseDelta = math::Vec(distance, 3);
		target->onDragMove(e);
	};
	drag(50);
	CHECK(near(m->getStrength(), drumcvlayout::strengthAt(middle + 50)));
	drag(500);
	CHECK(m->getStrength() == 1);
	// Back from beyond the end, it is where the mouse is.
	drag(-550);
	CHECK(near(m->getStrength(), 0.5f) && secondsToTrigger(m) == -1);
	play(m, 6, [&]() { m->playHit(); });

	APP->engine->bypassModule(m, true);
	press(middle, y);
	m->processBypass(engine::Module::ProcessArgs{48000.f, 1.f / 48000, 0});
	APP->engine->bypassModule(m, false);
	CHECK(secondsToTrigger(m) == -1);
	m->setStrength(1);
	CHECK(APP->history->actionIndex == undoSteps + 2); // both of the mode
}

static void testPanel() {
	delete modelDrumCv->createModuleWidget(NULL); // as the module browser does
	M* m = newModule(8);
	app::ModuleWidget* widget = modelDrumCv->createModuleWidget(m);
	CHECK(widget->box.size.x == 450 && widget->getInputs().size() == 12 && widget->getOutputs().size() == 11);
	CHECK(widget->getParams().size() == 42);
	// These need Rack's window in every step.
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children))
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);

	// Only the current mode's rings can be used, and each only outside its knob.
	for (M::Mode mode : {M::VARIATION, M::VELOCITY, M::VARIATION}) {
		m->setMode(mode);
		widget->step();
		bool velocity = mode == M::VELOCITY;
		for (int c = 0; c < COLUMNS; c++) {
			app::ParamWidget *knob = widget->getParam(M::VOLTS_PARAM + c), *ring = widget->getParam((velocity ? M::VELOCITY_PARAM : M::VARIATION_PARAM) + c);
			CHECK(widget->getParam(M::VELOCITY_PARAM + c)->visible == velocity && widget->getParam(M::VARIATION_PARAM + c)->visible == !velocity);
			math::Vec center = knob->box.getCenter();
			auto hovered = [&](float x, float y) {
				widget::Widget::HoverEvent e;
				widget::EventContext context;
				e.context = &context;
				e.pos = center.plus(math::Vec(x, y));
				widget->Widget::onHover(e); // ModuleWidget's own needs a rack
				return context.target;
			};
			CHECK(hovered(0, 0) == knob && hovered(-9, 5) == knob && hovered(17.4f, 0) == ring && hovered(-12.3f, -12.3f) == ring);
		}
	}

	// With a cable in a CV's input, its only ring is the input's amount.
	for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
		m->setMode(mode);
		for (bool patched : {true, false}) {
			m->inputs[M::CV_INPUT + 3].channels = patched;
			widget->step();
			for (int c = 0; c < COLUMNS; c++) {
				const bool cv = patched && c == 3;
				CHECK(widget->getParam(M::CV_AMOUNT_PARAM + c)->visible == cv);
				CHECK(widget->getParam(M::VELOCITY_PARAM + c)->visible == (!cv && mode == M::VELOCITY));
				CHECK(widget->getParam(M::VARIATION_PARAM + c)->visible == (!cv && mode == M::VARIATION));
			}
		}
	}

	APP->scene = new app::Scene;
	testStrip(m, widget);
	testCommandClick(m, widget);
	testSpace(m, widget);

	// The mode's switch: each press is the other mode, as one undo step. A click on a
	// name chooses that mode.
	const drumcvlayout::Point middle = drumcvlayout::MODE_SWITCH;
	auto nameOf = [&](M::Mode mode) {
		const standard::Rect r = modeswitch::area(middle, mode == M::VELOCITY);
		return math::Vec(r.x + r.w / 2, r.y + r.h / 2);
	};
	auto clickAt = [&](math::Vec pos, int mods = 0) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = pos;
		e.mods = mods;
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		CHECK(context.target);
		context.target->onDragStart(widget::Widget::DragStartEvent());
		context.target->onDragEnd(widget::Widget::DragEndEvent());
		return context.target;
	};
	auto* modeSwitch = widget->getParam(M::MODE_PARAM);
	m->setMode(M::VARIATION);
	for (M::Mode mode : {M::VELOCITY, M::VARIATION, M::VELOCITY}) {
		const M::Mode before = m->getMode();
		const int steps = APP->history->actionIndex;
		CHECK(clickAt(math::Vec(middle.x, middle.y)) == modeSwitch);
		CHECK(m->getMode() == mode && APP->history->actionIndex == steps + 1);
		APP->history->undo();
		CHECK(m->getMode() == before);
		APP->history->redo();
		CHECK(m->getMode() == mode);
	}
	// All of the drawn switch is it, and nothing above or below.
	for (float x : {-10.f, 10.f})
		for (float y : {-6.5f, 6.5f}) {
			const M::Mode before = m->getMode();
			CHECK(clickAt(math::Vec(middle.x + x, middle.y + y)) == modeSwitch && m->getMode() != before);
		}
	CHECK(!modeSwitch->box.contains(math::Vec(middle.x, middle.y - 9)) && !modeSwitch->box.contains(math::Vec(middle.x, middle.y + 9)));
	// A double-click doesn't reset it, as it would for Rack's own switches.
	modeSwitch->onDoubleClick(widget::Widget::DoubleClickEvent());
	CHECK(m->getMode() == M::VELOCITY);
	for (M::Mode mode : {M::VARIATION, M::VARIATION, M::VELOCITY}) {
		clickAt(nameOf(mode));
		CHECK(m->getMode() == mode);
	}
	// The switch's menu has what both names' menus have.
	ui::Menu switchMenu;
	modeSwitch->appendContextMenu(&switchMenu);
	std::vector<std::string> items;
	for (widget::Widget* child : switchMenu.children)
		if (auto* item = dynamic_cast<ui::MenuItem*>(child)) items.push_back(item->text);
	CHECK((items == std::vector<std::string>{"Reset all drift", "Reset all velocity changes", "Add drift in velocity mode"}));

	// A right-click on a mode's name offers to reset that mode's amounts, whichever
	// shows. It is one undo step, and gray when there is nothing to reset.
	m->loadModule(*Library::load().findModule("SSF Entity Metalloid"));
	for (M::Mode shown : {M::VARIATION, M::VELOCITY})
		for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
			m->setMode(shown);
			const Settings before = m->getSettings();
			auto rightClick = [&]() {
				widget::EventContext context;
				widget::Widget::ButtonEvent e;
				e.context = &context;
				e.pos = nameOf(mode);
				e.button = GLFW_MOUSE_BUTTON_RIGHT;
				e.action = GLFW_PRESS;
				widget->Widget::onButton(e);
				auto* menu = APP->scene->children.back()->getFirstDescendantOfType<ui::Menu>();
				CHECK(context.target && menu && menu->children.size() == (mode == M::VELOCITY ? 2 : 1) && m->getMode() == shown);
				return dynamic_cast<ui::MenuItem*>(menu->children.front());
			};
			ui::MenuItem* item = rightClick();
			CHECK(item->text == (mode == M::VARIATION ? "Reset all drift" : "Reset all velocity changes") && !item->disabled);
			item->doAction(false);
			const Settings after = m->getSettings();
			CHECK(!m->hasAmounts(mode) && m->hasAmounts(mode == M::VARIATION ? M::VELOCITY : M::VARIATION));
			CHECK(after.volts == before.volts && m->getMode() == shown);
			CHECK(rightClick()->disabled);
			APP->history->undo();
			CHECK(m->getSettings() == before);
		}

	// Cmd-click on a mode's name or badge resets that mode's amounts, whichever mode
	// shows. On the switch or on VARIATION MODE it resets both. The mode, the knobs and
	// the CV inputs' amounts stay, and it is one undo step.
	const math::Vec onSwitch(middle.x, middle.y), onCaption(middle.x, drumcvlayout::PLAY_CAPTIONS);
	auto badgeOf = [&](M::Mode mode) {
		const standard::Point p = modeswitch::badge(middle, mode == M::VELOCITY);
		return math::Vec(p.x, p.y);
	};
	auto lettersOf = [&](M::Mode mode) {
		const standard::Point p = modeswitch::name(middle, mode == M::VELOCITY);
		return math::Vec(p.x, p.y);
	};
	struct Place {
		math::Vec pos;
		bool drift, velocity;
	};
	const std::vector<Place> places = {
		{badgeOf(M::VARIATION), true, false}, {lettersOf(M::VARIATION), true, false},
		{badgeOf(M::VELOCITY), false, true}, {lettersOf(M::VELOCITY), false, true},
		{onSwitch, true, true}, {onCaption, true, true},
	};
	set(m, M::CV_AMOUNT_PARAM + 2, 0.5f);
	for (M::Mode shown : {M::VARIATION, M::VELOCITY})
		for (const Place& place : places) {
			m->setMode(shown);
			for (int c = 0; c < COLUMNS; c++) {
				set(m, M::VELOCITY_PARAM + c, 0.5f);
				set(m, M::VARIATION_PARAM + c, 0.25f);
			}
			const Settings before = m->getSettings();
			Settings expected = before;
			if (place.drift) expected.variation = {};
			if (place.velocity) expected.velocity = {};
			const int steps = APP->history->actionIndex;
			for (int click = 0; click < 2; click++) { // the second has nothing left to do
				clickAt(place.pos, RACK_MOD_CTRL);
				CHECK(m->getSettings() == expected && m->getMode() == shown && m->getCvAmounts()[2] == 0.5f);
				CHECK(APP->history->actionIndex == steps + 1);
			}
			APP->history->undo();
			CHECK(m->getSettings() == before && m->getMode() == shown);
			// A plain click resets nothing.
			if (place.pos.y != onCaption.y) clickAt(place.pos);
			CHECK(m->getSettings() == before);
		}
	set(m, M::CV_AMOUNT_PARAM + 2, 0);
	// A plain click on VARIATION MODE goes to the panel, which can be dragged there.
	{
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = onCaption;
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		CHECK(!context.target);
	}

	// The SOUND menu lists every sound of the module, and each one loads.
	const ModulePreset bia = *Library::load().findModule("Basimilus Iteritas Alter");
	m->loadModule(bia);
	for (const SoundPreset& sound : bia.sounds) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(370, 46);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		auto* soundMenu = APP->scene->children.back()->getFirstDescendantOfType<ui::Menu>();
		CHECK(soundMenu);
		ui::MenuItem* found = nullptr;
		size_t listed = 0;
		for (widget::Widget* child : soundMenu->children)
			if (auto* item = dynamic_cast<ui::MenuItem*>(child)) {
				listed += bia.findSound(item->text) != nullptr;
				if (item->text == sound.name) found = item;
			}
		CHECK(found && listed == bia.sounds.size());
		found->doAction(false);
		CHECK(m->soundName() == sound.name && m->getSettings() == sound.settings && m->getText(M::NOTE_TEXT) == sound.note);
	}

	ui::Menu menu;
	widget->appendContextMenu(&menu);
	int options = 0;
	for (widget::Widget* child : menu.children) {
		auto* item = dynamic_cast<ui::MenuItem*>(child);
		if (!item || item->text != "Add drift in velocity mode") continue;
		options++;
		for (bool on : {true, false}) {
			item->doAction(false);
			CHECK(m->variesInVelocity() == on);
			APP->history->undo();
			CHECK(m->variesInVelocity() == !on);
			APP->history->redo();
			CHECK(m->variesInVelocity() == on);
		}
	}
	CHECK(options == 1);
	int submenus = 0;
	for (widget::Widget* child : menu.children)
		if (auto* item = dynamic_cast<ui::MenuItem*>(child)) // the wait, then the ranges
			if (ui::Menu* sub = item->createChildMenu()) {
				CHECK(sub->children.size() == (submenus++ ? COLUMNS : 3));
				delete sub;
			}
	CHECK(submenus == 2);
}

////////////////////
// The knobs' names
////////////////////

/** Gives a test a user folder of its own, inside the one that main() made. */
struct UserFolder {
	std::string before = asset::userDir;
	explicit UserFolder(const std::string& name) {
		asset::userDir += "/" + name;
		system::createDirectories(asset::userDir);
	}
	~UserFolder() { asset::userDir = before; }
	/** From here on nothing can be written. */
	void breakIt() {
		std::ofstream(before + "/no-folder") << "x";
		asset::userDir = before + "/no-folder";
	}
};

static ModulePreset find(const std::string& module) {
	const Library library = Library::load();
	const ModulePreset* preset = library.findModule(module);
	CHECK(preset);
	return *preset;
}
static std::string savedLabel(const std::string& module, int column) { return find(module).columns[column].label; }
static std::string label(M* m, int column) {
	CHECK(m->getText(M::LABEL_TEXT + column) == m->getColumn(column).label);
	return m->getColumn(column).label;
}
/** Types a name and leaves the label. */
static void rename(M* m, int column, const std::string& name) {
	m->editText(M::LABEL_TEXT + column, name);
	m->saveLabels();
}
static void undo(M* m) {
	APP->history->undo();
	m->saveLabels();
}
static void redo(M* m) {
	APP->history->redo();
	m->saveLabels();
}
/** What a patch from before version 2.5.1 has. */
static json_t* oldPatch(M* m) {
	json_t* root = m->toJson();
	CHECK(json_object_del(json_object_get(root, "data"), "labelsFollowModule") == 0);
	return root;
}
static size_t userFiles() { return system::getEntries(Library::userFolder()).size(); }

static const std::string PERC = "SSF Entity Ultra-Perc", METALLOID = "SSF Entity Metalloid";

static void testLabelFiles() {
	UserFolder folder("label-files");
	const ModulePreset factory = find(PERC);
	const Labels builtIn = labelsOf(factory.columns);
	CHECK(factory.factoryLabels == builtIn);

	// Unchanged labels need no file.
	CHECK(saveLabels(PERC, builtIn) == SaveResult::SAVED && userFiles() == 0);
	CHECK(saveLabels("Nobody", builtIn) == SaveResult::NO_NAME && saveLabels("", builtIn) == SaveResult::NO_NAME && userFiles() == 0);

	Labels mine = builtIn;
	mine[2] = "TONE";
	mine[4] = ""; // no name is a name too
	CHECK(saveLabels(PERC, mine) == SaveResult::SAVED && userFiles() == 1);
	const std::string path = system::getEntries(Library::userFolder())[0];
	json_t* root = json_load_file(path.c_str(), 0, NULL);
	json_t* list = json_object_get(root, "labels");
	CHECK(json_array_size(list) == COLUMNS && !json_object_get(root, "columns"));
	for (int c = 0; c < COLUMNS; c++) {
		json_t* item = json_array_get(list, c);
		CHECK(c == 2 || c == 4 ? json_string_value(item) == mine[c] : json_is_null(item));
	}
	json_decref(root);

	// Only the labels change.
	ModulePreset changed = find(PERC);
	CHECK(changed.factory && labelsOf(changed.columns) == mine && changed.factoryLabels == builtIn && changed.sounds.size() == factory.sounds.size());
	for (int c = 0; c < COLUMNS; c++) CHECK(changed.columns[c].range == factory.columns[c].range && changed.columns[c].used == factory.columns[c].used);

	// Sounds and labels keep each other.
	Program p;
	p.module = PERC;
	p.settings.volts[6] = 3;
	CHECK(saveSound("Rim", p, false) == SaveResult::SAVED && labelsOf(find(PERC).columns) == mine);
	mine[0] = "PITCH";
	CHECK(saveLabels(PERC, mine) == SaveResult::SAVED && labelsOf(find(PERC).columns) == mine);
	CHECK(find(PERC).findSound("Rim") && find(PERC).findSound("Rim")->settings.volts[6] == 3);

	// The built-in labels again: no list.
	CHECK(saveLabels(PERC, builtIn) == SaveResult::SAVED && labelsOf(find(PERC).columns) == builtIn && find(PERC).findSound("Rim"));
	CHECK(read(path).find("labels") == std::string::npos && userFiles() == 1);

	// The user's own module has them in its columns.
	Columns columns = defaultColumns();
	columns[3].range = Range(-2, 3);
	columns[9].used = false;
	CHECK(saveModule("Mine", columns, false) == SaveResult::SAVED);
	p.module = "Mine";
	CHECK(saveSound("Tom", p, false) == SaveResult::SAVED);
	CHECK(saveLabels("Mine", mine) == SaveResult::SAVED);
	const ModulePreset own = find("Mine");
	CHECK(labelsOf(own.columns) == mine && own.columns[3].range == Range(-2, 3) && !own.columns[9].used && own.sounds.size() == 1);
	for (const std::string& file : system::getEntries(Library::userFolder())) CHECK(read(file).find("\"labels\"") == std::string::npos);

	// By hand: a short list, a name that is too long, and lists that make no sense.
	system::removeRecursively(Library::userFolder());
	write("a.json", "{\"module\": \"" + PERC + "\", \"labels\": [null, \"MUCH TOO LONG\"]}");
	CHECK(savedLabel(PERC, 0) == "V/OCT" && savedLabel(PERC, 1) == "MUCH TOO" && savedLabel(PERC, 2) == "HARM" && Library::load().problems.empty());
	for (const char* bad : {"5", "[1]", "[null,null,null,null,null,null,null,null,null,null,null]"}) {
		write("a.json", "{\"module\": \"" + PERC + "\", \"labels\": " + bad + "}");
		CHECK(Library::load().problems.size() == 1 && savedLabel(PERC, 1) == "DETUNE");
	}
}

static void testRenaming() {
	UserFolder folder("renaming");
	M *m = newModule(20), *same = newModule(21), *different = newModule(22);
	m->loadModule(find(PERC));
	same->loadModule(find(PERC));
	different->loadModule(find(METALLOID));
	const std::string otherLabel = label(different, 2);
	m->saveLabels();
	CHECK(userFiles() == 0); // choosing a module writes nothing

	// Typing alone writes nothing. Leaving the label does, for every Drum CV with the module.
	m->editText(M::LABEL_TEXT + 2, "TONE");
	CHECK(userFiles() == 0 && label(same, 2) == "HARM");
	m->saveLabels();
	CHECK(savedLabel(PERC, 2) == "TONE" && label(m, 2) == "TONE" && label(same, 2) == "TONE" && label(different, 2) == otherLabel);
	CHECK(same->paramQuantities[M::VOLTS_PARAM + 2]->name == "TONE");
	undo(m);
	CHECK(savedLabel(PERC, 2) == "HARM" && label(m, 2) == "HARM" && label(same, 2) == "HARM");
	redo(m);
	CHECK(savedLabel(PERC, 2) == "TONE" && label(m, 2) == "TONE" && label(same, 2) == "TONE");

	// It stays with the module: for its sounds, and when it is chosen again.
	m->loadSound(find(PERC).sounds[0]);
	CHECK(label(m, 2) == "TONE");
	m->loadModule(find(METALLOID));
	CHECK(label(m, 2) == otherLabel);
	m->loadModule(find(PERC));
	CHECK(label(m, 2) == "TONE");

	// The note isn't a label.
	const std::string before = read(system::getEntries(Library::userFolder())[0]);
	m->editText(M::NOTE_TEXT, "a note");
	m->saveLabels();
	CHECK(read(system::getEntries(Library::userFolder())[0]) == before);

	// Undoing a rename, and then the choice before it, both without leaving the label.
	m->loadModule(find(METALLOID));
	rename(m, 0, "X");
	CHECK(savedLabel(METALLOID, 0) == "X" && label(different, 0) == "X");
	APP->history->undo();
	APP->history->undo();
	m->saveLabels();
	CHECK(m->moduleName() == PERC && label(m, 2) == "TONE" && savedLabel(PERC, 2) == "TONE");
	const std::string builtIn = find(METALLOID).factoryLabels[0];
	CHECK(savedLabel(METALLOID, 0) == builtIn && label(different, 0) == builtIn);

	// Restoring is one undo step, saved in the same way.
	rename(m, 5, "SECOND");
	const int steps = APP->history->actionIndex;
	m->restoreLabels(find(PERC));
	m->saveLabels();
	CHECK(APP->history->actionIndex == steps + 1 && labelsOf(find(PERC).columns) == find(PERC).factoryLabels);
	CHECK(label(m, 2) == "HARM" && label(m, 5) == "B-DECAY" && label(same, 2) == "HARM");
	undo(m);
	CHECK(label(m, 2) == "TONE" && label(m, 5) == "SECOND" && savedLabel(PERC, 2) == "TONE" && savedLabel(PERC, 5) == "SECOND" && label(same, 5) == "SECOND");
	redo(m);
	CHECK(label(m, 2) == "HARM" && savedLabel(PERC, 2) == "HARM" && label(same, 2) == "HARM");

	// The user's own module.
	CHECK(saveModule("Mine", defaultColumns(), false) == SaveResult::SAVED);
	m->loadModule(find("Mine"));
	rename(m, 9, "LAST");
	CHECK(savedLabel("Mine", 9) == "LAST" && !find("Mine").factory);
	undo(m);
	CHECK(savedLabel("Mine", 9) == "CV 10");

	// Without a drum module, or with one that isn't here, a name stays in the patch.
	const size_t files = userFiles();
	for (const char* name : {"", "Not Here"}) {
		ModulePreset none;
		none.name = name;
		none.columns = defaultColumns();
		m->loadModule(none);
		rename(m, 1, "LOCAL");
		CHECK(label(m, 1) == "LOCAL" && userFiles() == files && !m->couldNotSaveLabels());
		M* copy = newModule(name[0] ? 24 : 23);
		copy->fromJson(m->toJson());
		CHECK(label(copy, 1) == "LOCAL");
	}
}

static void testLabelsInPatches() {
	UserFolder folder("label-patches");
	M *m = newModule(30), *copy = newModule(31);
	m->loadModule(find(PERC));
	json_t *patch = m->toJson(), *old = oldPatch(m);
	M* typed = newModule(32);
	typed->loadModule(find(PERC));
	typed->editText(M::LABEL_TEXT + 6, "MINE"); // still being edited
	json_t *unsaved = typed->toJson(), *oldTyped = oldPatch(typed);
	auto open = [&](json_t* root) {
		copy->fromJson(root);
		copy->saveLabels(); // nothing to save
	};
	open(patch);
	open(oldTyped);
	CHECK(userFiles() == 0 && label(copy, 6) == "MINE");

	rename(m, 2, "TONE");
	const std::string path = system::getEntries(Library::userFolder())[0], before = read(path);
	// A patch shows the module's current names, also an old one that has the built-in names.
	for (json_t* root : {patch, old}) {
		open(root);
		CHECK(label(copy, 2) == "TONE" && label(copy, 6) == "N-FREQ");
		open(copy->toJson());
		CHECK(label(copy, 2) == "TONE");
	}
	// Names that were typed in an old patch are kept, and so are names that weren't saved.
	for (json_t* root : {oldTyped, unsaved}) {
		open(root);
		CHECK(label(copy, 2) == "HARM" && label(copy, 6) == "MINE");
		open(copy->toJson());
		CHECK(label(copy, 2) == "HARM" && label(copy, 6) == "MINE");
		copy->loadSound(find(PERC).sounds[0]);
		CHECK(label(copy, 6) == "MINE");
		// Another Drum CV's rename leaves them alone.
		rename(m, 3, "LONG");
		CHECK(label(copy, 3) == "LENGTH");
		undo(m);
	}
	CHECK(read(path) == before);

	// Choosing the module takes its names. Undoing that gives back the patch's own.
	open(oldTyped);
	copy->loadModule(find(PERC));
	CHECK(label(copy, 2) == "TONE" && label(copy, 6) == "N-FREQ");
	undo(copy);
	CHECK(label(copy, 6) == "MINE" && read(path) == before);
	open(copy->toJson());
	CHECK(label(copy, 6) == "MINE" && label(copy, 2) == "HARM");

	// A rename makes the whole set the module's.
	rename(copy, 0, "PITCH");
	for (M* each : {copy, m}) CHECK(label(each, 0) == "PITCH" && label(each, 2) == "HARM" && label(each, 6) == "MINE");
	CHECK(labelsOf(find(PERC).columns) == labelsOf(copy->getProgram().columns));
	// From then on that patch follows the module, and so does an old one with the same names.
	json_t *follows = copy->toJson(), *sameNames = oldPatch(copy);
	rename(m, 0, "NOTE");
	CHECK(label(copy, 0) == "NOTE");
	open(follows);
	CHECK(label(copy, 0) == "NOTE");
	rename(m, 0, "PITCH");
	open(sameNames);
	rename(m, 0, "NOTE");
	CHECK(label(copy, 0) == "NOTE");

	// Without the module, the patch's names are all there is.
	CHECK(saveModule("Mine", defaultColumns(), false) == SaveResult::SAVED);
	m->loadModule(find("Mine"));
	rename(m, 4, "FOUR");
	json_t *mine = m->toJson(), *oldMine = oldPatch(m);
	rename(m, 4, "FIVE");
	open(mine);
	CHECK(label(copy, 4) == "FIVE");
	open(oldMine);
	CHECK(label(copy, 4) == "FOUR");
	UserFolder elsewhere("elsewhere");
	open(mine);
	CHECK(label(copy, 4) == "FOUR" && copy->moduleName() == "Mine" && userFiles() == 0);
}

static void testLabelsNotSaved() {
	UserFolder folder("labels-not-saved");
	M* m = newModule(40);
	m->loadModule(find(PERC));
	const std::string good = asset::userDir;
	folder.breakIt();
	rename(m, 2, "TONE");
	CHECK(m->couldNotSaveLabels() && label(m, 2) == "TONE" && savedLabel(PERC, 2) == "HARM");
	m->loadSound(find(PERC).sounds[0]);
	CHECK(m->couldNotSaveLabels() && label(m, 2) == "TONE");
	M* copy = newModule(41);
	copy->fromJson(m->toJson());
	CHECK(label(copy, 2) == "TONE" && !copy->couldNotSaveLabels());
	// The next rename tries again, with all the names.
	asset::userDir = good;
	rename(m, 3, "LONG");
	CHECK(!m->couldNotSaveLabels() && savedLabel(PERC, 2) == "TONE" && savedLabel(PERC, 3) == "LONG");
}

/** The panel saves once no label is selected any more, and the MODULE menu can restore. */
static void testLabelPanel() {
	UserFolder folder("label-panel");
	M* m = newModule(50);
	m->loadModule(find(PERC));
	app::ModuleWidget* widget = modelDrumCv->createModuleWidget(m);
	std::vector<ui::TextField*> fields;
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children)) {
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);
		if (auto* field = dynamic_cast<ui::TextField*>(child)) fields.push_back(field);
	}
	CHECK(fields.size() == COLUMNS + 1);
	widget->step();
	CHECK(fields[2]->text == "HARM");

	APP->event->setSelectedWidget(fields[2]);
	for (const char* text : {"T", "TO", "TONE"}) {
		fields[2]->setText(text);
		widget->step();
	}
	APP->event->setSelectedWidget(fields[3]); // as Tab does
	fields[3]->setText("LONG");
	widget->step();
	CHECK(userFiles() == 0);
	APP->event->setSelectedWidget(fields[COLUMNS]); // the note
	widget->step();
	CHECK(savedLabel(PERC, 2) == "TONE" && savedLabel(PERC, 3) == "LONG");
	APP->event->setSelectedWidget(NULL);
	APP->history->undo();
	widget->step();
	CHECK(savedLabel(PERC, 2) == "TONE" && savedLabel(PERC, 3) == "LENGTH");

	auto openMenu = [&]() {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(drumcvlayout::MODULE.x + 5, drumcvlayout::MODULE.y + 5);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		auto* menu = APP->scene->children.back()->getFirstDescendantOfType<ui::Menu>();
		CHECK(menu);
		return menu;
	};
	auto restoreItem = [&]() -> ui::MenuItem* {
		for (widget::Widget* child : openMenu()->children)
			if (auto* item = dynamic_cast<ui::MenuItem*>(child))
				if (item->text == "Restore built-in names") return item;
		return nullptr;
	};
	auto saysNotSaved = [&]() {
		for (widget::Widget* child : openMenu()->children)
			if (auto* text = dynamic_cast<ui::MenuLabel*>(child))
				if (text->text.find("Couldn't save the new knob names") == 0) return true;
		return false;
	};
	CHECK(restoreItem() && !restoreItem()->disabled && !saysNotSaved());
	restoreItem()->doAction(false);
	widget->step();
	CHECK(fields[2]->text == "HARM" && savedLabel(PERC, 2) == "HARM" && restoreItem()->disabled);
	APP->history->undo();
	widget->step();
	CHECK(fields[2]->text == "TONE" && savedLabel(PERC, 2) == "TONE" && !restoreItem()->disabled);

	// Only for built-in modules.
	CHECK(saveModule("Mine", defaultColumns(), false) == SaveResult::SAVED);
	m->loadModule(find("Mine"));
	CHECK(!restoreItem());
	m->loadModule(find(PERC));

	const std::string good = asset::userDir;
	folder.breakIt();
	m->editText(M::LABEL_TEXT, "PITCH");
	widget->step();
	CHECK(saysNotSaved() && fields[0]->text == "PITCH");
	asset::userDir = good;
	m->editText(M::LABEL_TEXT + 1, "TUNE");
	widget->step();
	CHECK(!saysNotSaved() && savedLabel(PERC, 0) == "PITCH");

	// Deleted while a label is being edited.
	APP->event->setSelectedWidget(fields[4]);
	fields[4]->setText("GONE");
	widget->step();
	CHECK(savedLabel(PERC, 4) == "GAIN");
	APP->event->setSelectedWidget(NULL);
	delete widget;
	CHECK(savedLabel(PERC, 4) == "GONE");
}

////////////////////
// Adding and deleting, and the sounds' notes
////////////////////

static std::string savedNote(const std::string& module, const std::string& sound) {
	const ModulePreset preset = find(module);
	const SoundPreset* found = preset.findSound(sound);
	CHECK(found);
	return found->note;
}
/** Whether a user's file has this text. */
static bool inFiles(const std::string& text) {
	for (const std::string& path : system::getEntries(Library::userFolder()))
		if (system::isFile(path) && read(path).find(text) != std::string::npos) return true;
	return false;
}
/** Types a note and leaves the box. */
static void typeNote(M* m, const std::string& note) {
	m->editText(M::NOTE_TEXT, note);
	m->saveNote();
}

static void testDeleting() {
	UserFolder folder("deleting");
	const std::string factoryFile = Library::factoryFolder() + "/ssf_entity_ultra_perc.json", factory = read(factoryFile);
	Program p;
	p.module = PERC;
	CHECK(deleteModule(PERC) == SaveResult::IS_FACTORY && deleteSound(PERC, "Snare") == SaveResult::IS_FACTORY);
	CHECK(deleteModule("Nobody") == SaveResult::NO_NAME && deleteSound(PERC, "Nothing") == SaveResult::NO_NAME && deleteSound("Nobody", "x") == SaveResult::NO_NAME);
	CHECK(userFiles() == 0);

	// The last sound takes the file with it.
	CHECK(saveSound("Rim", p, false) == SaveResult::SAVED && saveSound("Tick", p, false) == SaveResult::SAVED && userFiles() == 1);
	CHECK(deleteSound(PERC, "Rim") == SaveResult::SAVED && !find(PERC).findSound("Rim") && find(PERC).findSound("Tick") && userFiles() == 1);
	CHECK(deleteSound(PERC, "Tick") == SaveResult::SAVED && userFiles() == 0 && read(factoryFile) == factory);

	// Labels, notes and what this version doesn't know all stay, whatever is saved.
	const std::string LABELS = "\"labels\": [null, \"MINE\"]", NOTES = "\"notes\": {\"Snare\": \"by hand\", \"Later\": \"unknown sound\"}";
	write("a.json", "{\"module\": \"" + PERC + "\", \"future\": {\"x\": [1, 2]}, " + LABELS + ", " + NOTES
		+ ", \"sounds\": [{\"name\": \"Rim\", \"color\": \"red\"}, {\"name\": \"Tick\"}]}");
	auto intact = [&]() {
		json_t* root = json_load_file((Library::userFolder() + "/a.json").c_str(), 0, NULL);
		CHECK(root);
		json_t* notes = json_object_get(root, "notes");
		CHECK(json_array_size(json_object_get(json_object_get(root, "future"), "x")) == 2);
		CHECK(json_string_value(json_object_get(notes, "Later")) == std::string("unknown sound"));
		CHECK(savedLabel(PERC, 1) == "MINE" && savedNote(PERC, "Snare") == "by hand" && userFiles() == 1 && Library::load().problems.empty());
		json_decref(root);
	};
	intact();
	CHECK(deleteSound(PERC, "Tick") == SaveResult::SAVED);
	intact();
	CHECK(saveNote(PERC, "Rim", "a note") == SaveResult::SAVED && inFiles("\"color\": \"red\""));
	intact();
	p.settings.volts[6] = 3;
	CHECK(saveSound("Rim", p, true) == SaveResult::SAVED && find(PERC).findSound("Rim")->settings.volts[6] == 3 && inFiles("\"color\": \"red\""));
	intact();
	Labels labels = labelsOf(find(PERC).columns);
	labels[5] = "SECOND";
	CHECK(saveLabels(PERC, labels) == SaveResult::SAVED);
	intact();
	CHECK(deleteSound(PERC, "Rim") == SaveResult::SAVED && !inFiles("red"));
	intact();
	// A file with nothing else to it but something unknown isn't removed.
	write("a.json", "{\"module\": \"" + PERC + "\", \"future\": 1, \"sounds\": [{\"name\": \"Rim\"}]}");
	CHECK(deleteSound(PERC, "Rim") == SaveResult::SAVED && inFiles("future"));
	system::removeRecursively(Library::userFolder());

	// My module stays without its sounds. Deleted, its file can be put back.
	Columns columns = defaultColumns();
	columns[0].range = Range(-3, 3);
	p.module = "Mine";
	write("broken.json", "{\"module\": \"Mine\", ");
	write("others.json", "{\"module\": \"Other\", \"columns\": []}");
	for (int round = 0; round < 2; round++) {
		CHECK(saveModule("Mine", columns, false) == SaveResult::SAVED && saveSound("Tom", p, false) == SaveResult::SAVED);
		if (round == 0) CHECK(deleteSound("Mine", "Tom") == SaveResult::SAVED && find("Mine").sounds.empty() && find("Mine").columns[0].range == Range(-3, 3));
		CHECK(deleteModule("Mine") == SaveResult::SAVED && !Library::load().findModule("Mine"));
		CHECK(system::getEntries(Library::deletedFolder()).size() == size_t(round + 1));
	}
	CHECK(read(Library::userFolder() + "/broken.json") == "{\"module\": \"Mine\", " && Library::load().findModule("Other") && Library::load().problems.size() == 1);
	CHECK(system::rename(Library::deletedFolder() + "/mine_2.json", Library::userFolder() + "/mine.json") && find("Mine").findSound("Tom"));
}

static void testNoteFiles() {
	UserFolder folder("note-files");
	const std::string factoryFile = Library::factoryFolder() + "/ssf_entity_ultra_perc.json", factory = read(factoryFile);
	const std::string builtIn = savedNote(PERC, "Snare");
	auto snare = []() { return *find(PERC).findSound("Snare"); };
	CHECK(!snare().noteChanged && snare().factoryNote == builtIn);
	CHECK(saveNote(PERC, "Snare", builtIn) == SaveResult::SAVED && userFiles() == 0);
	CHECK(saveNote(PERC, "Nothing", "x") == SaveResult::NO_NAME && saveNote("Nobody", "Snare", "x") == SaveResult::NO_NAME && saveNote("", "", "x") == SaveResult::NO_NAME && userFiles() == 0);

	for (const char* note : {"Say \"when\"\nü", ""}) { // no note is a note too
		CHECK(saveNote(PERC, "Snare", note) == SaveResult::SAVED && snare().note == note && snare().noteChanged && snare().factoryNote == builtIn);
		CHECK(snare().factory && snare().settings == find(PERC).sounds[0].settings && userFiles() == 1);
	}
	CHECK(saveNote(PERC, "Snare", builtIn) == SaveResult::SAVED && !snare().noteChanged && snare().note == builtIn && userFiles() == 0);
	CHECK(read(factoryFile) == factory);

	for (const char* bad : {"5", "[]", "{\"Snare\": 1}"}) {
		write("a.json", "{\"module\": \"" + PERC + "\", \"notes\": " + bad + "}");
		CHECK(Library::load().problems.size() == 1 && snare().note == builtIn);
	}
}

static void testNotes() {
	UserFolder folder("notes");
	M* m = newModule(60);
	const ModulePreset bia = find("Basimilus Iteritas Alter");
	const std::string snareNote = bia.findSound("Snare")->note, kickNote = bia.findSound("Kick")->note;
	auto choose = [&](const std::string& sound) { m->loadSound(*find(bia.name).findSound(sound)); };
	auto note = [&]() { return m->getText(M::NOTE_TEXT); };
	m->loadModule(bia);
	m->saveNote();
	CHECK(userFiles() == 0 && m->soundName() == "Snare"); // choosing writes nothing

	// It is saved when the edit ends, and belongs to the sound.
	m->editText(M::NOTE_TEXT, "my snare");
	CHECK(userFiles() == 0);
	m->saveNote();
	CHECK(savedNote(bia.name, "Snare") == "my snare" && savedNote(bia.name, "Kick") == kickNote);
	choose("Kick");
	CHECK(note() == kickNote);
	choose("Snare");
	CHECK(note() == "my snare");
	APP->history->undo();
	APP->history->undo();
	m->saveNote();
	CHECK(note() == "my snare" && savedNote(bia.name, "Snare") == "my snare");
	APP->history->undo();
	m->saveNote();
	CHECK(note() == snareNote && savedNote(bia.name, "Snare") == snareNote && userFiles() == 0);
	APP->history->redo();
	m->saveNote();
	CHECK(note() == "my snare" && savedNote(bia.name, "Snare") == "my snare");

	// Another sound or module chosen in the middle of an edit.
	m->editText(M::NOTE_TEXT, "half");
	choose("Kick");
	CHECK(savedNote(bia.name, "Snare") == "half" && savedNote(bia.name, "Kick") == kickNote && note() == kickNote);
	m->editText(M::NOTE_TEXT, "kick half");
	m->loadModule(find(PERC));
	CHECK(savedNote(bia.name, "Kick") == "kick half" && note() == savedNote(PERC, "Snare") && !inFiles(PERC));
	// Undoing a text edit and the choice before it, both before anything is saved.
	m->editText(M::NOTE_TEXT, "perc");
	m->saveNote();
	APP->history->undo();
	APP->history->undo();
	m->saveNote();
	CHECK(m->soundName() == "Kick" && note() == "kick half" && savedNote(bia.name, "Kick") == "kick half" && !inFiles(PERC));

	// Of my own sound, only the note is saved.
	Program p = m->getProgram();
	CHECK(saveSound("Boom", p, false) == SaveResult::SAVED);
	choose("Boom");
	const Settings saved = m->getSettings();
	set(m, M::VOLTS_PARAM + 1, 4.5f);
	typeNote(m, "");
	const SoundPreset boom = *find(bia.name).findSound("Boom");
	CHECK(boom.note.empty() && !boom.noteChanged && boom.settings == saved && !(m->getSettings() == saved));
	APP->history->undo();
	m->saveNote();
	CHECK(savedNote(bia.name, "Boom") == "kick half");

	// Restoring is one undo step, and leaves the labels.
	choose("Snare");
	rename(m, 0, "NOTE");
	const int steps = APP->history->actionIndex;
	m->restoreNote(*find(bia.name).findSound("Snare"));
	m->saveNote();
	CHECK(APP->history->actionIndex == steps + 1 && note() == snareNote && !find(bia.name).findSound("Snare")->noteChanged && savedLabel(bia.name, 0) == "NOTE");
	APP->history->undo();
	m->saveNote();
	CHECK(note() == "half" && savedNote(bia.name, "Snare") == "half" && savedNote(bia.name, "Kick") == "kick half");
	m->restoreLabels(find(bia.name));
	m->saveLabels();
	CHECK(savedLabel(bia.name, 0) == "PITCH" && savedNote(bia.name, "Snare") == "half");

	// A patch with another note keeps it, writes nothing, and saves it once it's edited.
	json_t* patch = m->toJson();
	typeNote(m, "newer");
	M* copy = newModule(61);
	copy->fromJson(patch);
	copy->saveNote();
	CHECK(copy->getText(M::NOTE_TEXT) == "half" && savedNote(bia.name, "Snare") == "newer");
	typeNote(copy, "half!");
	CHECK(savedNote(bia.name, "Snare") == "half!");
	// An edit that hadn't ended is dropped with the settings it was for.
	copy->editText(M::NOTE_TEXT, "gone");
	copy->fromJson(patch);
	copy->saveNote();
	CHECK(savedNote(bia.name, "Snare") == "half!");
	copy->editText(M::NOTE_TEXT, "gone");
	copy->onReset(engine::Module::ResetEvent());
	copy->saveNote();
	CHECK(savedNote(bia.name, "Snare") == "half!");

	// Without a sound, or with one that isn't here, it stays in the patch.
	m->setPresetNames(bia.name, "", false);
	typeNote(m, "nowhere");
	m->setPresetNames(bia.name, "Not Here", false);
	typeNote(m, "nowhere either");
	CHECK(note() == "nowhere either" && !inFiles("nowhere") && !m->couldNotSaveNote());

	// It couldn't be saved: the patch has it, and the next edit tries again.
	choose("Snare");
	const std::string good = asset::userDir;
	folder.breakIt();
	typeNote(m, "kept");
	CHECK(m->couldNotSaveNote() && note() == "kept");
	json_t* kept = m->toJson();
	copy->fromJson(kept);
	CHECK(copy->getText(M::NOTE_TEXT) == "kept");
	asset::userDir = good;
	CHECK(savedNote(bia.name, "Snare") == "half!");
	typeNote(m, "kept too");
	CHECK(!m->couldNotSaveNote() && savedNote(bia.name, "Snare") == "kept too");
}

/** A double-click selects all the text, even if the mouse moves before the button is released. */
static void testDoubleClick() {
	struct Field : TextBox {
		int getTextPosition(math::Vec) override { return 2; } // the real one needs Rack's window
	};
	Field field;
	field.text = "Knobs noon";
	const int length = field.text.size();
	auto press = [&]() {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		field.onButton(e);
		field.onDragStart(widget::Widget::DragStartEvent());
	};
	auto move = [&]() {
		widget::EventContext context;
		widget::Widget::DragHoverEvent e;
		e.context = &context;
		e.origin = &field;
		field.onDragHover(e);
	};
	press();
	CHECK(field.cursor == 2 && field.selection == 2);
	press();
	field.onDoubleClick(widget::Widget::DoubleClickEvent());
	CHECK(field.selection == 0 && field.cursor == length);
	move();
	CHECK(field.selection == 0 && field.cursor == length);
	// The next press places the cursor again, and dragging selects from there.
	press();
	CHECK(field.cursor == 2 && field.selection == 2);
	field.selection = 5;
	field.cursor = 5;
	move();
	CHECK(field.cursor == 2 && field.selection == 5);
}

/** The menus as they are used, with the mouse and the keys. */
static void testMenus() {
	UserFolder folder("menus");
	M* m = newModule(70);
	app::ModuleWidget* widget = modelDrumCv->createModuleWidget(m);
	std::vector<ui::TextField*> fields;
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children)) {
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);
		if (auto* field = dynamic_cast<ui::TextField*>(child)) fields.push_back(field);
	}
	ui::TextField* note = fields.back();
	CHECK(std::string(dynamic_cast<TextBox*>(note)->fontFile).find("SpaceMono") != std::string::npos);
	for (ui::TextField* field : fields) CHECK(dynamic_cast<SelectAllField*>(field));
	typedef std::vector<std::string> Texts;
	auto lastMenu = []() {
		auto* menu = APP->scene->children.back()->getFirstDescendantOfType<ui::Menu>();
		CHECK(menu);
		return menu;
	};
	auto open = [&](drumcvlayout::Rect r) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(r.x + 5, r.y + 5);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		return lastMenu();
	};
	auto item = [](ui::Menu* menu, const std::string& text) -> ui::MenuItem* {
		for (widget::Widget* child : menu->children)
			if (auto* item = dynamic_cast<ui::MenuItem*>(child))
				if (item->text == text) return item;
		return nullptr;
	};
	auto says = [](ui::Menu* menu, const std::string& text) {
		for (widget::Widget* child : menu->children)
			if (auto* label = dynamic_cast<ui::MenuLabel*>(child))
				if (label->text.find(text) != std::string::npos) return true;
		return false;
	};
	/** Clicks as Rack does it. Returns whether the menu closes. */
	auto click = [](ui::MenuItem* item) {
		CHECK(item && !item->disabled);
		widget::EventContext context;
		widget::Widget::ActionEvent e;
		e.context = &context;
		e.consume(item);
		item->onAction(e);
		return context.consumed;
	};
	/** The items below the lists that change with what is chosen. */
	auto actions = [&](drumcvlayout::Rect r) {
		Texts texts;
		bool below = false;
		for (widget::Widget* child : open(r)->children) {
			if (dynamic_cast<ui::MenuSeparator*>(child)) below = true;
			auto* item = dynamic_cast<ui::MenuItem*>(child);
			if (below && item && item->text != "Open the folder with yours") texts.push_back(item->text);
		}
		return texts;
	};
	/** Opens a menu with something to type, and checks what the box has in it. */
	auto dialog = [&](drumcvlayout::Rect r, const std::string& text, const std::string& suggestion) {
		CHECK(click(item(open(r), text)));
		ui::Menu* menu = lastMenu();
		auto* field = menu->getFirstDescendantOfType<ui::TextField>();
		CHECK(field && field->text == suggestion && APP->event->selectedWidget == field);
		return menu;
	};
	auto type = [&](ui::Menu* menu, const std::string& name) {
		menu->getFirstDescendantOfType<ui::TextField>()->setText(name);
		widget::EventContext context;
		widget::Widget::SelectKeyEvent e;
		e.context = &context;
		e.action = GLFW_PRESS;
		e.key = GLFW_KEY_ENTER;
		menu->getFirstDescendantOfType<ui::TextField>()->onSelectKey(e);
	};
	using drumcvlayout::MODULE;
	using drumcvlayout::SOUND;
	const Texts ADD = {"Add a module…", "Save a copy of this module…"};

	// Without a module.
	CHECK(actions(MODULE) == ADD);
	ui::Menu* empty = open(SOUND);
	CHECK(empty->children.size() == 1 && says(empty, "Add a module…"));

	// Adding a module. No name that is taken is ever replaced.
	set(m, M::VOLTS_PARAM, 4);
	int steps = APP->history->actionIndex;
	ui::Menu* menu = dialog(MODULE, "Add a module…", "");
	type(menu, " ");
	CHECK(says(menu, "Type a name"));
	for (int i = 0; i < 2; i++) {
		type(menu, PERC);
		CHECK(says(menu, "A factory preset has this name"));
	}
	CHECK(userFiles() == 0 && m->moduleName().empty());
	type(menu, " My Drum ");
	CHECK(m->moduleName() == "My Drum" && m->soundName().empty() && APP->history->actionIndex == steps + 1 && m->getSettings().volts[0] == 4);
	CHECK(!find("My Drum").factory && find("My Drum").sounds.empty() && labelsOf(find("My Drum").columns) == labelsOf(defaultColumns()));
	menu = dialog(MODULE, "Add a module…", "");
	for (int i = 0; i < 2; i++) {
		type(menu, "My Drum");
		CHECK(says(menu, "You have a module with this name"));
	}
	APP->history->undo();
	CHECK(m->moduleName().empty());
	APP->history->redo();
	// The names of its knobs are its own from the start.
	APP->event->setSelectedWidget(fields[0]);
	widget->step();
	fields[0]->setText("PITCH");
	APP->event->setSelectedWidget(NULL);
	widget->step();
	CHECK(savedLabel("My Drum", 0) == "PITCH" && !m->getProgram().ownLabels);

	// Adding sounds.
	CHECK(actions(SOUND) == Texts{"Add a sound…"} && says(open(SOUND), "No sounds for My Drum yet"));
	type(dialog(SOUND, "Add a sound…", ""), "Tom");
	CHECK(m->soundName() == "Tom" && find("My Drum").findSound("Tom")->settings == m->getSettings());
	CHECK((actions(SOUND) == Texts{"Add a sound…", "Update Tom", "Delete Tom…"}));
	set(m, M::VOLTS_PARAM, 1);
	menu = dialog(SOUND, "Add a sound…", "");
	type(menu, "Tom");
	CHECK(says(menu, "Replace it?") && find("My Drum").findSound("Tom")->settings.volts[0] == 4);
	type(menu, "Tom");
	CHECK(find("My Drum").findSound("Tom")->settings.volts[0] == 1);
	set(m, M::VOLTS_PARAM, 2);
	CHECK(click(item(open(SOUND), "Update Tom")) && find("My Drum").findSound("Tom")->settings.volts[0] == 2 && savedLabel("My Drum", 0) == "PITCH");

	// The user's own can be replaced by a copy of itself, which keeps the sounds.
	m->setRange(3, Range(0, 8));
	menu = dialog(MODULE, "Save a copy of this module…", "My Drum");
	type(menu, "My Drum");
	CHECK(says(menu, "Replace it?") && find("My Drum").columns[3].range == Range(0, 5));
	type(menu, "My Drum");
	CHECK(find("My Drum").columns[3].range == Range(0, 8) && find("My Drum").sounds.size() == 1 && m->soundName() == "Tom");

	// A factory module: sounds can be added, but its own can't be changed.
	click(item(open(MODULE), PERC));
	CHECK((actions(MODULE) == Texts{"Add a module…", "Save a copy of this module…", "Restore built-in names"}));
	CHECK(actions(SOUND) == Texts{"Add a sound…"});
	menu = dialog(SOUND, "Add a sound…", "");
	type(menu, "Snare");
	CHECK(says(menu, "A factory preset has this name"));
	type(menu, "Rim");
	CHECK(m->soundName() == "Rim" && find(PERC).findSound("Rim") && find(PERC).factory);
	type(dialog(MODULE, "Save a copy of this module…", ""), "Copy");
	CHECK(m->moduleName() == "Copy" && m->soundName().empty() && find("Copy").columns[0].range == find(PERC).columns[0].range);
	APP->history->undo();

	// Typing a note, and then opening the menu: it is saved, and the menu knows it.
	click(item(open(SOUND), "Snare"));
	widget->step();
	const std::string builtIn = note->text;
	APP->event->setSelectedWidget(note);
	note->setText("typed");
	widget->step();
	CHECK(!inFiles("typed"));
	APP->event->setSelectedWidget(NULL); // as Rack does at any click
	click(item(open(SOUND), "Snare"));
	widget->step();
	CHECK(note->text == "typed" && savedNote(PERC, "Snare") == "typed");
	APP->event->setSelectedWidget(note);
	note->setText("typed more");
	widget::EventContext context;
	widget::Widget::SelectKeyEvent enter;
	enter.context = &context;
	enter.action = GLFW_PRESS;
	enter.key = GLFW_KEY_ENTER;
	note->onSelectKey(enter);
	widget->step();
	CHECK(savedNote(PERC, "Snare") == "typed more");
	APP->history->undo();
	widget->step();
	const std::string undone = savedNote(PERC, "Snare");
	CHECK(undone == note->text && undone != "typed more");
	APP->history->redo();
	widget->step();
	CHECK(savedNote(PERC, "Snare") == "typed more");
	CHECK((actions(SOUND) == Texts{"Add a sound…", "Restore the built-in note"}));
	click(item(open(SOUND), "Restore the built-in note"));
	widget->step();
	CHECK(note->text == builtIn && savedNote(PERC, "Snare") == builtIn && actions(SOUND) == Texts{"Add a sound…"});

	// Deleting a sound takes two clicks. The settings stay.
	click(item(open(SOUND), "Rim"));
	set(m, M::VOLTS_PARAM + 2, 3.5f);
	const Settings settings = m->getSettings();
	ui::MenuItem* remove = item(open(SOUND), "Delete Rim…");
	CHECK(!click(remove) && remove->text == "Delete Rim? Click again" && find(PERC).findSound("Rim"));
	CHECK(click(remove) && !find(PERC).findSound("Rim") && m->soundName().empty() && m->moduleName() == PERC && m->getSettings() == settings);

	// When nothing can be written, the menu stays open and says so.
	click(item(open(MODULE), "My Drum"));
	CHECK(m->soundName() == "Tom");
	const std::string good = asset::userDir;
	ui::MenuItem *update = item(open(SOUND), "Update Tom"), *removeTom = item(open(SOUND), "Delete Tom…"), *removeDrum = item(open(MODULE), "Delete My Drum…");
	menu = dialog(SOUND, "Add a sound…", "");
	ui::Menu* adding = dialog(MODULE, "Add a module…", "");
	auto refuse = [&](bool refuse) { CHECK(chmod(Library::userFolder().c_str(), refuse ? 0500 : 0700) == 0); };
	refuse(true);
	CHECK(!click(update) && update->text.find("Couldn't write") == 0);
	CHECK(!click(removeTom) && !click(removeTom) && removeTom->text.find("Couldn't write") == 0);
	CHECK(!click(removeDrum) && removeDrum->text == "Delete My Drum and its sound? Click again" && !click(removeDrum) && removeDrum->text.find("Couldn't write") == 0);
	type(menu, "New");
	type(adding, "New");
	CHECK(says(menu, "Couldn't write") && says(adding, "Couldn't write"));
	note->setText("only here");
	widget->step();
	CHECK(says(open(SOUND), "Couldn't save the new note") && note->text == "only here");
	CHECK(m->moduleName() == "My Drum" && m->soundName() == "Tom" && find("My Drum").findSound("Tom"));
	refuse(false);
	CHECK(click(update) && savedNote("My Drum", "Tom") == "only here");

	// Deleting a module.
	const Program before = m->getProgram();
	CHECK((actions(MODULE) == Texts{"Add a module…", "Save a copy of this module…", "Delete My Drum…"}));
	CHECK(click(removeDrum) && !Library::load().findModule("My Drum"));
	const Program after = m->getProgram();
	CHECK(after.module.empty() && after.sound.empty() && after.note == before.note && after.settings == before.settings && labelsOf(after.columns) == labelsOf(before.columns));
	CHECK(actions(MODULE) == ADD && system::getEntries(Library::deletedFolder()).size() == 1);

	// The panel is deleted in the middle of an edit.
	m->loadModule(find(PERC));
	widget->step();
	APP->event->setSelectedWidget(note);
	note->setText("last words");
	widget->step();
	CHECK(!inFiles("last words"));
	APP->event->setSelectedWidget(NULL);
	delete widget;
	CHECK(savedNote(PERC, "Snare") == "last words");
}

int main() {
	const char* temp = getenv("TMPDIR");
	std::string made = std::string(temp ? temp : "/tmp") + "/drum-cv-test-XXXXXX";
	CHECK(mkdtemp(&made[0]));
	asset::userDir = made;
	asset::systemDir = "/Applications/VCV Rack 2 Pro.app/Contents/Resources"; // for the size of Rack's own switch
	Context* context = new Context;
	contextSet(context);
	context->engine = new engine::Engine;
	context->history = new history::State;
	context->event = new widget::EventState;
	pluginInstance = new Plugin;
	pluginInstance->path = ".";
	pluginInstance->slug = "Magpie";
	pluginInstance->addModel(modelDrumCv);
	rack::plugin::plugins.push_back(pluginInstance);

	testPlaying();
	testVariation();
	testVelocityWithoutVariation();
	testEditing();
	testReset();
	testCvInputs();
	testFactory();
	testLoading();
	testSaving();
	testUserPresets();
	testPanel();
	testLabelFiles();
	testRenaming();
	testLabelsInPatches();
	testLabelsNotSaved();
	testLabelPanel();
	testDeleting();
	testNoteFiles();
	testNotes();
	testDoubleClick();
	testMenus();
	system::removeRecursively(made);

	printf("drum cv module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
