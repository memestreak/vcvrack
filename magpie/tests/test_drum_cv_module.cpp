// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real Drum CV module, its presets and its panel, without Rack running.
#include <fstream>
#include <unistd.h>
#include "DrumCvModule.hpp"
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
	CHECK(M::VOLTS_PARAM == 0 && M::VELOCITY_PARAM == 10 && M::VARIATION_PARAM == 20 && M::TRIGGER_PARAM == 30 && M::TRIGGER_VELOCITY_PARAM == 31);
	CHECK(M::MODE_PARAM == 32 && M::PLAY_PARAM == 33 && M::TRIG_INPUT == 0 && M::VELOCITY_INPUT == 1);
	CHECK(M::TRIG_OUTPUT == 0 && M::CV_OUTPUT == 1 && M::OUTPUTS_LEN == 11);

	for (int c = 0; c < COLUMNS; c++) {
		set(m, M::VOLTS_PARAM + c, 2 + c * 0.1f);
		set(m, M::VELOCITY_PARAM + c, -1.5f);
	}
	set(m, M::TRIGGER_PARAM, 8);
	set(m, M::TRIGGER_VELOCITY_PARAM, -3);
	auto knob = [](int c) { return 2 + c * 0.1f; };
	auto hardest = [](int c) { return 0.5f + c * 0.1f; };

	// Opened, it holds the knobs' voltages without a trigger.
	CHECK(m->getMode() == M::VARIATION);
	run(m, 0.1f);
	CHECK(near(cv(m, 0), 2) && near(cv(m, 9), 2.9f) && trigger(m) == 0 && m->lights[M::HIT_LIGHT].getBrightness() == 0);

	// VARIATION: always the knobs alone, whatever the VELOCITY jack says. The strength
	// buttons do nothing, not even later.
	CHECK(nearAll(playJack(m, 8, 0), knob) && nearAll(playJack(m, 8, 5), knob));
	CHECK(nearAll(play(m, 8, [&]() { pressButton(m); }), knob));
	for (int strength = 0; strength < STRENGTHS; strength++) {
		m->playStrength(strength);
		CHECK(secondsToTrigger(m) == -1 && m->lights[M::STRENGTH_LIGHT + strength].getBrightness() == 0);
	}
	m->setMode(M::VELOCITY);
	CHECK(secondsToTrigger(m) == -1);

	// VELOCITY: the softest is the knob, the hardest has all of the amount added,
	// and the buttons and the VELOCITY jack agree, both with TRIG IN and the trigger button.
	for (int strength = 0; strength < STRENGTHS; strength++) {
		float hardness = strength / 7.f, level = 8 - 3 * hardness;
		Numbers fromKey = play(m, level, [&]() {
			m->playStrength(strength);
			run(m, 0.5f / 48000);
			CHECK(m->lights[M::STRENGTH_LIGHT + strength].getBrightness() > 0.9f);
		});
		Numbers fromJack = playJack(m, level, 10 * hardnessOf(strength));
		Numbers fromButton = play(m, level, [&]() { pressButton(m); });
		for (int c = 0; c < COLUMNS; c++)
			CHECK(near(fromKey[c], 2 + c * 0.1f - 1.5f * hardness) && near(fromJack[c], fromKey[c]) && near(fromButton[c], fromKey[c]));
	}
	run(m, 1);
	CHECK(m->lights[M::STRENGTH_LIGHT + 7].getBrightness() < 0.01f);
	// Without the VELOCITY jack, TRIG IN and the trigger button play the hardest hit. The
	// button pressed last isn't remembered.
	m->inputs[M::VELOCITY_INPUT].channels = 0;
	CHECK(nearAll(play(m, 8, [&]() { m->playStrength(0); }), knob));
	CHECK(nearAll(play(m, 5, [&]() { pressButton(m); }), hardest));
	CHECK(nearAll(play(m, 5, [&]() { m->playHit(); }), hardest));
	CHECK(nearAll(play(m, 5, [&]() { setJack(m, M::TRIG_INPUT, 10); }), hardest));
	CHECK(secondsToTrigger(m) == -1); // once for each rise
	setJack(m, M::TRIG_INPUT, 0);

	// A velocity that comes half a millisecond late still counts, and the trigger
	// waits for it. Later changes don't.
	setJack(m, M::VELOCITY_INPUT, 0);
	run(m, 0.05f);
	setJack(m, M::TRIG_INPUT, 10);
	run(m, 0.0005f);
	setJack(m, M::VELOCITY_INPUT, 10);
	CHECK(near(secondsToTrigger(m), 0.005f) && near(cv(m, 0), 0.5f) && near(trigger(m), 5));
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
	CHECK(m->getMode() == M::VELOCITY && nearAll(play(m, 8, [&]() { m->playStrength(0); }), knob));

	// After the softest hit, a turned knob is heard as it is.
	set(m, M::VOLTS_PARAM, 3);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3));
	set(m, M::VOLTS_PARAM, 2);
	CHECK(nearAll(play(m, 5, [&]() { m->playStrength(7); }), hardest));
	m->setMode(M::VARIATION);

	// A turned knob is heard at once, at the last hit's strength, without a trigger.
	set(m, M::VOLTS_PARAM, 4.5f);
	CHECK(secondsToTrigger(m) == -1 && near(cv(m, 0), 3) && near(cv(m, 1), 0.6f));
	CHECK(near(play(m, 8, [&]() { pressButton(m); })[0], 4.5f));

	for (int ms : M::SETTLE_MS) {
		m->setSettleMs(ms);
		pressButton(m);
		CHECK(near(secondsToTrigger(m), ms / 1000.f));
		run(m, 0.05f);
	}
	m->setSettleMs(5);

	// Bypassed: 0 V, and no hit is saved up.
	APP->engine->bypassModule(m, true);
	m->playStrength(7);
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
	CHECK(near(cv(m, 0), 4.5f) && trigger(m) == 8);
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
	CHECK(near(play(m, 5, [&]() { m->playStrength(7); })[0], 2.5f));
	set(m, M::VELOCITY_PARAM, -2);
	set(m, M::VOLTS_PARAM, 4);
	run(m, 0.001f);
	CHECK(near(cv(m, 0), 3));
	m->setMode(M::VARIATION);
	play(m, 8, [&]() { pressButton(m); });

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
			if (mode == M::VELOCITY) each->playStrength(7);
			else pressButton(each);
		};
		for (M* each : {m, twin}) each->setMode(mode);
		for (int i = 0; i < 20; i++) {
			// play() checks that nothing changes until the next hit.
			Numbers volts = play(m, 5, [&]() { start(m); });
			CHECK(std::fabs(volts[0] - center) <= 0.5001f && volts[0] != last && volts[1] == 3);
			CHECK(volts == play(twin, 5, [&]() { start(twin); })); // the same seed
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
	auto strength = [&](int i) { return play(m, 5, [&]() { m->playStrength(i); })[0]; };
	auto button = [&]() { return play(m, 5, [&]() { pressButton(m); })[0]; };
	auto differs = [](std::function<float()> hit) {
		float first = hit();
		return hit() != first || hit() != first;
	};
	for (bool varies : {false, true, false}) {
		m->setVariesInVelocity(varies);
		m->setMode(M::VELOCITY);
		m->inputs[M::VELOCITY_INPUT].channels = 0;
		for (int i = 0; i < STRENGTHS; i++) CHECK(varies || near(strength(i), 2 + i / 7.f));
		CHECK(differs([&]() { return strength(3); }) == varies && differs(button) == varies);
		CHECK(varies || near(playJack(m, 5, 0)[0], 2) && near(playJack(m, 5, 10)[0], 3));
		CHECK(differs([&]() { return playJack(m, 5, 4)[0]; }) == varies);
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
	CHECK(knob->name == "TÖNEÜÄÖß" && velocity->name == "TÖNEÜÄÖß velocity amount" && variation->name == "TÖNEÜÄÖß variation amount");
	history->undo();
	CHECK(m->getColumn(0).label == "CV 1" && m->outputInfos[M::CV_OUTPUT]->name == "1: CV 1");
}

static void testReset() {
	M* m = newModule(9);
	const ModulePreset perc = *Library::load().findModule("SSF Entity Metalloid");
	m->loadModule(perc);
	const Settings before = m->getSettings();
	CHECK(before.triggerVelocity != 0 && before.velocity != Numbers{} && before.variation != Numbers{});
	for (M::Mode shown : {M::VARIATION, M::VELOCITY})
		for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
			m->setMode(shown);
			CHECK(m->hasAmounts(mode));
			m->resetAmounts(mode);
			CHECK(!m->hasAmounts(mode));
			Settings expected = before;
			if (mode == M::VARIATION) expected.variation = {};
			else {
				expected.velocity = {};
				expected.triggerVelocity = 0;
			}
			CHECK(m->getSettings() == expected && m->getMode() == shown && m->soundName() == perc.sounds[0].name);
			m->resetAmounts(mode); // nothing left to do, and nothing to undo
			APP->history->undo();
			CHECK(m->getSettings() == before);
		}
}

static void testFactory() {
	Library library = Library::load();
	CHECK(library.problems.empty() && library.modules.size() == 9);
	const std::vector<std::string> steady = {"PITCH", "V/OCT", "MODE", "RANGE", "A-PROG", "B-PROG", "MODEL", "GAIN", "N-VCA", "A-VCA", "B-VCA", "DELAY", "LEVEL", "VELOCITY"};
	for (const ModulePreset& preset : library.modules) {
		CHECK(preset.factory && !preset.sounds.empty());
		for (const Column& column : preset.columns)
			CHECK(column.range.isValid() && string::UTF8Length(column.label) <= LABEL_LENGTH && column.used == !column.label.empty());
		for (const SoundPreset& sound : preset.sounds) {
			CHECK(sound.factory && !sound.name.empty() && !sound.note.empty() && preset.findSound(sound.name) == &sound);
			const Settings& s = sound.settings;
			Settings held = s;
			clampSettings(held, preset.columns);
			CHECK(held == s && near(TRIGGER_RANGE.clamp(s.trigger + s.triggerVelocity), s.trigger + s.triggerVelocity));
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
	const Settings& hat = library.findModule("SSF Entity Metalloid")->sounds[0].settings;
	CHECK(hat.trigger == 8 && hat.triggerVelocity == 2 && bia->sounds[0].settings.trigger == 5);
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
	set(m, M::TRIGGER_PARAM, 9);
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
	p.settings.trigger = 7;
	p.settings.triggerVelocity = -2;

	// Never over the factory's.
	std::string factoryFile = Library::factoryFolder() + "/ssf_entity_ultra_perc.json", before = read(factoryFile);
	CHECK(!before.empty());
	CHECK(saveModule(PERC, p.columns, true) == SaveResult::IS_FACTORY && saveSound("Snare", p, true) == SaveResult::IS_FACTORY);
	CHECK(saveModule("", p.columns, true) == SaveResult::NO_NAME && saveSound("", p, true) == SaveResult::NO_NAME);

	// My sound for a factory module goes in my folder, after the factory's.
	CHECK(saveSound("Rim", p, false) == SaveResult::SAVED && read(factoryFile) == before);
	Library library = Library::load();
	const ModulePreset* perc = library.findModule(PERC);
	CHECK(library.modules.size() == 9 && perc->factory && perc->sounds.size() == 2 && perc->sounds[0].factory && !perc->sounds[1].factory);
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
	CHECK(Library::load().modules.size() == 9);
	std::ofstream(folder + "/file") << "x";
	asset::userDir = folder + "/file";
	CHECK(Library::load().modules.size() == 9 && saveModule("X", columns, false) == SaveResult::FAILED);
	asset::userDir = folder;
}

/** Cmd-click on a knob, a ring or the trigger button resets the amount that shows in
its column. Cmd-drag still turns the knob. */
static void testCommandClick(M* m, app::ModuleWidget* widget) {
	m->loadModule(*Library::load().findModule("SSF Entity Metalloid"));
	for (int c = 0; c < COLUMNS; c++) {
		set(m, M::VELOCITY_PARAM + c, 0.5f);
		set(m, M::VARIATION_PARAM + c, 0.25f);
	}
	const Settings before = m->getSettings();
	CHECK(before.triggerVelocity != 0);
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

		// The trigger has a velocity amount only, and no hit is played.
		math::Vec button = widget->getParam(M::PLAY_PARAM)->box.getCenter();
		Settings expected = before;
		if (mode == M::VELOCITY) expected.triggerVelocity = 0;
		for (math::Vec offset : {STILL, RING}) {
			if (offset.x != 0 && mode == M::VARIATION) continue; // no ring there
			widget::Widget* pressed = drag(button.plus(offset), RACK_MOD_CTRL, {ONE});
			CHECK((pressed == widget->getParam(M::PLAY_PARAM)) == (offset.x == 0));
			CHECK(m->getSettings() == expected && m->params[M::PLAY_PARAM].getValue() == 0);
			if (mode == M::VELOCITY) APP->history->undo();
			CHECK(m->getSettings() == before);
		}
		drag(button, RACK_MOD_CTRL, {FAR}); // let go elsewhere
		CHECK(m->getSettings() == before && m->params[M::PLAY_PARAM].getValue() == 0);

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
		CHECK(near(secondsToTrigger(m), 0.005f) && near(trigger(m), TRIGGER_RANGE.clamp(before.trigger + before.triggerVelocity))); // the hardest hit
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

static void testPanel() {
	delete modelDrumCv->createModuleWidget(NULL); // as the module browser does
	M* m = newModule(8);
	app::ModuleWidget* widget = modelDrumCv->createModuleWidget(m);
	CHECK(widget->box.size.x == 450 && widget->getInputs().size() == 2 && widget->getOutputs().size() == 11);
	CHECK(widget->getParams().size() == 33); // all but the mode, which has buttons
	// These need Rack's window in every step.
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children))
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);

	// Only the current mode's rings can be used, and each only outside its knob.
	for (M::Mode mode : {M::VARIATION, M::VELOCITY, M::VARIATION}) {
		m->setMode(mode);
		widget->step();
		bool velocity = mode == M::VELOCITY;
		CHECK(widget->getParam(M::TRIGGER_VELOCITY_PARAM)->visible == velocity && widget->getParam(M::TRIGGER_PARAM)->visible);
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

	// RESET empties the rings that show.
	m->loadModule(*Library::load().findModule("SSF Entity Metalloid"));
	for (M::Mode mode : {M::VELOCITY, M::VARIATION}) {
		m->setMode(mode);
		Settings before = m->getSettings();
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(290, 102);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e);
		Settings after = m->getSettings();
		CHECK(after.volts == before.volts && after.trigger == before.trigger);
		CHECK(mode == M::VELOCITY ? after.velocity == Numbers{} && after.triggerVelocity == 0 && after.variation == before.variation : after.variation == Numbers{});
	}

	APP->scene = new app::Scene;
	testCommandClick(m, widget);
	testSpace(m, widget);

	// A right-click on a mode's button offers to reset that mode's amounts, whichever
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
				e.pos = math::Vec(mode == M::VARIATION ? 348 : 412, 102);
				e.button = GLFW_MOUSE_BUTTON_RIGHT;
				e.action = GLFW_PRESS;
				widget->Widget::onButton(e);
				auto* menu = APP->scene->children.back()->getFirstDescendantOfType<ui::Menu>();
				CHECK(context.target && menu && menu->children.size() == (mode == M::VELOCITY ? 2 : 1) && m->getMode() == shown);
				return dynamic_cast<ui::MenuItem*>(menu->children.front());
			};
			ui::MenuItem* item = rightClick();
			CHECK(item->text == (mode == M::VARIATION ? "Reset all variation" : "Reset all velocity changes") && !item->disabled);
			item->doAction(false);
			const Settings after = m->getSettings();
			CHECK(!m->hasAmounts(mode) && m->hasAmounts(mode == M::VARIATION ? M::VELOCITY : M::VARIATION));
			CHECK(after.volts == before.volts && after.trigger == before.trigger && m->getMode() == shown);
			CHECK(rightClick()->disabled);
			APP->history->undo();
			CHECK(m->getSettings() == before);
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
		if (!item || item->text != "Add variation in velocity mode") continue;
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

int main() {
	const char* temp = getenv("TMPDIR");
	std::string made = std::string(temp ? temp : "/tmp") + "/drum-cv-test-XXXXXX";
	CHECK(mkdtemp(&made[0]));
	asset::userDir = made;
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
	testFactory();
	testLoading();
	testSaving();
	testUserPresets();
	testPanel();
	system::removeRecursively(made);

	printf("drum cv module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
