// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real Capture module, its files and its panel, without Rack running.
#include <fstream>
#include <patch.hpp>
#include <sys/stat.h>
#include <unistd.h>
#include "CaptureLayout.hpp"
#include "CaptureModule.hpp"
#include "CaptureScreen.hpp"
#include "ScreenWidget.hpp"
#include "check.hpp"

using namespace rack;
using namespace capture;
Plugin* pluginInstance = nullptr;
extern Model* modelCapture;
typedef CaptureModule M;

static const float RATE = 48000;
static bool near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

static M* newModule(int64_t id) {
	auto* m = new M;
	m->id = id;
	m->model = modelCapture;
	APP->engine->addModule(m);
	for (engine::Output& output : m->outputs) output.channels = 1;
	return m;
}
static void connect(M* m, bool left, bool right) {
	m->inputs[M::LEFT_INPUT].channels = left;
	m->inputs[M::RIGHT_INPUT].channels = right;
}

/** Answers the module's trigger with a beep of 0.1 s, 20 ms later, as loud as its
velocity. The right side is half as loud. */
struct Drum {
	M* m;
	float gain = 0.5f;
	int sinceHit = 1 << 30, hits = 0;
	float volts = 0, lastTrigger = 0;
	std::vector<float> velocities = {};

	void step() {
		float trigger = m->outputs[M::TRIG_OUTPUT].getVoltage();
		sinceHit++;
		if (trigger > 0 && lastTrigger == 0) {
			sinceHit = 0;
			hits++;
			velocities.push_back(m->outputs[M::VELOCITY_OUTPUT].getVoltage());
			volts = velocities.back() * gain;
		}
		lastTrigger = trigger;
		int t = sinceHit - 960;
		float sound = t >= 0 && t < 4800 ? math::clamp(volts * std::cos(t * 0.1f), -10.f, 10.f) : 0;
		if (m->inputs[M::LEFT_INPUT].isConnected()) m->inputs[M::LEFT_INPUT].voltages[0] = sound;
		if (m->inputs[M::RIGHT_INPUT].isConnected()) m->inputs[M::RIGHT_INPUT].voltages[0] = sound / 2;
		m->process(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	}
	void run(float seconds) {
		for (int i = 0; i < seconds * RATE; i++) step();
	}
	/** Runs until the recording is over. */
	void finish() {
		for (int i = 0; m->isRecording(); i++) {
			CHECK(i < 1000);
			run(0.05f);
			m->update();
		}
	}
	void capture() {
		m->pressCapture();
		CHECK(m->isRecording());
		finish();
	}
};

static std::vector<TakePtr> takesOf(M* m) {
	std::vector<TakePtr> takes;
	for (int i = 0; i < SLOTS; i++) takes.push_back(m->getTake(i));
	return takes;
}

static void testRecording() {
	M* m = newModule(1);
	Drum drum{m};
	CHECK(m->getLayers() == 4 && m->getMode() == M::VARIATION && m->getStatus().text == "CAPTURE records 4 takes");
	drum.step();
	CHECK(m->outputs[M::VELOCITY_OUTPUT].getVoltage() == 10 && m->outputs[M::TRIG_OUTPUT].getVoltage() == 0);

	// Without a cable it only says so.
	connect(m, false, false);
	m->pressCapture();
	CHECK(!m->isRecording() && m->getStatus().warns);

	connect(m, true, true);
	m->pressCapture();
	drum.run(0.4f);
	CHECK(m->isRecording() && m->getStatus().text == "Recording 1 of 4" && m->activeSlot() == 0);
	m->setLayers(8);
	m->setMode(M::VELOCITY);
	CHECK(m->getLayers() == 4 && m->getMode() == M::VARIATION); // not while recording
	drum.finish();
	CHECK((drum.velocities == std::vector<float>{10, 10, 10, 10}) && m->getStatus().text == "4 takes, not saved yet" && !m->getStatus().warns);
	std::vector<TakePtr> first = takesOf(m);
	for (int i = 0; i < SLOTS; i++) CHECK(bool(first[i]) == (i < 4));
	CHECK(first[0]->channels == 2 && near(first[0]->peak, 5) && near(first[0]->frames() / RATE, 0.111f, 0.001f));
	CHECK(!m->hasPrevious() && m->getTakes().size() == 4);

	// VELOCITY steps up from the softest voltage.
	m->setMode(M::VELOCITY);
	m->setLayers(3);
	m->setSoftestVolts(2);
	drum.velocities.clear();
	connect(m, true, false);
	drum.capture();
	CHECK((drum.velocities == std::vector<float>{2, 6, 10}) && m->getTake(0)->channels == 1 && near(m->getTake(1)->peak, 3) && !m->getTake(3));
	CHECK(m->outputs[M::VELOCITY_OUTPUT].getVoltage() == 10);

	// The ones before come back, and then the new ones again.
	std::vector<TakePtr> second = takesOf(m);
	m->bringBack();
	CHECK(takesOf(m) == first);
	m->bringBack();
	CHECK(takesOf(m) == second);

	// Canceled: nothing changes.
	m->pressCapture();
	drum.run(0.6f);
	m->pressCapture();
	drum.finish();
	CHECK(takesOf(m) == second && m->getStatus().text.substr(0, 8) == "Canceled" && m->outputs[M::TRIG_OUTPUT].getVoltage() == 0);
	m->bringBack();
	CHECK(takesOf(m) == first);
	m->bringBack();

	// One take again, at its own velocity whatever is set for the next recording. Only
	// R is recorded as mono.
	m->setLayers(8);
	m->setMode(M::VARIATION);
	connect(m, false, true);
	drum.velocities.clear();
	m->retake(1);
	CHECK(m->isRecording() && !m->isReplacingAll() && m->activeSlot() == 1);
	drum.run(0.1f);
	CHECK(m->getStatus().text == "Recording take 2 again");
	drum.finish();
	CHECK(drum.velocities == std::vector<float>{6} && m->getTake(0) == second[0] && m->getTake(2) == second[2] && m->getTake(1) != second[1]);
	CHECK(m->getTake(1)->channels == 1 && near(m->getTake(1)->peak, 1.5f));
	m->bringBack();
	CHECK(takesOf(m) == second);
	m->retake(3); // never recorded
	CHECK(!m->isRecording());
	m->setLayers(3);
	m->setMode(M::VELOCITY);

	// No sound, and too much of it.
	drum.gain = 0;
	drum.capture();
	CHECK(takesOf(m) == second && m->getStatus().warns && m->getStatus().text == "No sound came in. Nothing was changed");
	drum.gain = 3;
	connect(m, true, false);
	drum.capture();
	CHECK(m->getStatus().warns && m->getStatus().text == "Too loud, clipped: take 2 3");
	m->setLayers(2);
	// That is only for the next recording. All takes stay.
	CHECK(m->getStatus().text == "3 takes, not saved yet" && m->getTakes().size() == 3);
	APP->history->undo();
	CHECK(m->getLayers() == 3);
	m->setLayers(99);
	CHECK(m->getLayers() == 8);
	m->setLayers(0);
	CHECK(m->getLayers() == 1);

	// Another sample rate, and bypassing, end a recording.
	m->pressCapture();
	drum.run(0.1f);
	m->onSampleRateChange(engine::Module::SampleRateChangeEvent());
	drum.finish();
	CHECK(m->getStatus().text.substr(0, 8) == "Canceled");
	m->pressCapture();
	drum.run(0.305f);
	CHECK(m->outputs[M::TRIG_OUTPUT].getVoltage() == 5);
	m->processBypass(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	CHECK(m->outputs[M::TRIG_OUTPUT].getVoltage() == 0);
	m->update();
	CHECK(!m->isRecording());

	std::vector<TakePtr> last = takesOf(m);
	m->onReset(engine::Module::ResetEvent());
	CHECK(m->getTakes().empty() && m->getSoftestVolts() == 0.1f);
	m->bringBack();
	CHECK(takesOf(m) == last);
}

static void testPlaying() {
	M* m = newModule(2);
	Drum drum{m};
	auto process = [&](float left, float right) {
		if (m->inputs[M::LEFT_INPUT].isConnected()) m->inputs[M::LEFT_INPUT].voltages[0] = left;
		if (m->inputs[M::RIGHT_INPUT].isConnected()) m->inputs[M::RIGHT_INPUT].voltages[0] = right;
		m->process(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
		return std::make_pair(m->outputs[M::LEFT_OUTPUT].getVoltage(), m->outputs[M::RIGHT_OUTPUT].getVoltage());
	};
	// The input goes through: stereo, and mono on both sides.
	connect(m, true, true);
	CHECK(process(3, 1) == std::make_pair(3.f, 1.f));
	m->outputs[M::RIGHT_OUTPUT].channels = 0;
	CHECK(process(3, 1).first == 2);
	m->outputs[M::RIGHT_OUTPUT].channels = 1;
	connect(m, true, false);
	CHECK(process(3, 0) == std::make_pair(3.f, 3.f));
	connect(m, false, true);
	CHECK(process(0, 1) == std::make_pair(1.f, 1.f));
	connect(m, true, true);

	m->pressPlayAll(); // nothing there
	process(0, 0);
	CHECK(!m->isPlayingAll() && m->activeSlot() == -1);
	drum.capture();
	process(0, 0);

	m->playTake(2);
	float loudest[2] = {};
	for (int i = 0; i < 4800; i++) {
		auto out = process(0, 0);
		CHECK(m->activeSlot() == 2 && !m->isPlayingAll());
		loudest[0] = std::max(loudest[0], out.first);
		loudest[1] = std::max(loudest[1], out.second);
	}
	CHECK(near(loudest[0], 5) && near(loudest[1], 2.5f));
	for (int i = 0; i < 4800; i++) process(0, 0);
	CHECK(m->activeSlot() == -1);

	m->setLayers(2);
	m->pressPlayAll();
	std::vector<int> order;
	for (int i = 0; i < 3 * RATE; i++) {
		process(0, 0);
		if (m->activeSlot() >= 0 && (order.empty() || order.back() != m->activeSlot())) order.push_back(m->activeSlot());
	}
	CHECK((order == std::vector<int>{0, 1, 2, 3}) && !m->isPlayingAll());
	m->pressPlayAll();
	process(0, 0);
	CHECK(m->isPlayingAll());
	m->pressPlayAll();
	process(0, 0);
	CHECK(!m->isPlayingAll() && m->activeSlot() == -1);

	// Takes live exactly as long as they are needed: one set back.
	std::weak_ptr<const Take> oldest = m->getTake(0);
	m->playTake(0);
	process(0, 0);
	drum.capture();
	CHECK(!oldest.expired());
	drum.capture();
	drum.step();
	m->update();
	drum.step();
	m->update();
	CHECK(oldest.expired());
}

static void testHittingAndClearing() {
	M* m = newModule(7);
	Drum drum{m};
	auto hits = [&](int slot) {
		drum.velocities.clear();
		m->hitSlot(slot);
		drum.step();
		int lit = m->activeSlot();
		drum.run(0.2f);
		CHECK(!m->isRecording() && m->activeSlot() == -1 && lit == (drum.velocities.empty() ? -1 : slot));
		return drum.velocities;
	};
	typedef std::vector<float> Volts;
	// Audio cables are only for recording.
	connect(m, false, false);
	CHECK(hits(0) == Volts{10} && hits(3) == Volts{10} && hits(4).empty());
	connect(m, true, false);
	m->setMode(M::VELOCITY);
	m->setLayers(3);
	m->setSoftestVolts(2);
	CHECK(hits(0) == Volts{2} && hits(1) == Volts{6} && hits(2) == Volts{10} && hits(3).empty());
	CHECK(m->getTakes().empty() && !m->getStatus().warns);
	// The same as what is recorded.
	drum.velocities.clear();
	drum.capture();
	CHECK((drum.velocities == Volts{2, 6, 10}));

	// A recording has the drum for itself, whichever came first.
	drum.velocities.clear();
	m->hitSlot(3);
	m->pressCapture();
	m->hitSlot(1);
	m->clear();
	drum.finish();
	CHECK((drum.velocities == Volts{2, 6, 10}) && m->getTakes().size() == 3);

	// CLEAR stops playing, and the menu brings the takes back.
	std::vector<TakePtr> takes = takesOf(m);
	m->pressPlayAll();
	drum.step();
	CHECK(m->isPlayingAll());
	m->clear();
	drum.step();
	CHECK(m->getTakes().empty() && !m->isPlayingAll() && m->activeSlot() == -1 && m->getStatus().text.substr(0, 7) == "Cleared");
	m->clear(); // nothing there, so it doesn't lose the ones from before
	CHECK(hits(1) == Volts{6});
	m->bringBack();
	CHECK(takesOf(m) == takes && !m->hasPrevious());
	// A new recording after CLEAR leaves them there too.
	m->clear();
	drum.capture();
	m->bringBack();
	CHECK(takesOf(m) == takes);

	// Bypassing ends a hit.
	m->clear();
	m->hitSlot(0);
	drum.run(0.015f);
	CHECK(m->outputs[M::TRIG_OUTPUT].getVoltage() == 5);
	m->processBypass(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	CHECK(m->outputs[M::TRIG_OUTPUT].getVoltage() == 0 && m->activeSlot() == -1);
}

static void testRemovingTakes() {
	M* m = newModule(12);
	Drum drum{m};
	connect(m, true, false);
	m->removeTakes({0, 1}); // nothing there
	CHECK(!m->hasPrevious());
	drum.capture();
	const std::vector<TakePtr> takes = takesOf(m);
	m->removeTakes({5});
	CHECK(takesOf(m) == takes && !m->hasPrevious());

	// The others stay where they are, and playing stops.
	m->pressPlayAll();
	drum.step();
	CHECK(m->isPlayingAll());
	m->removeTakes({1, 2});
	drum.step();
	CHECK(!m->isPlayingAll() && m->activeSlot() == -1 && m->getTakes().size() == 2);
	CHECK(m->getTake(0) == takes[0] && !m->getTake(1) && !m->getTake(2) && m->getTake(3) == takes[3]);
	CHECK(m->getStatus().text.substr(0, 15) == "Removed 2 takes" && !m->getStatus().warns);
	m->bringBack();
	CHECK(takesOf(m) == takes);
	m->bringBack(); // without them again

	// Their pads are silent now, although the next recording fills them: from a click,
	// TRIG IN and a MIDI button. The drum isn't hit either.
	m->inputs[M::TRIG_INPUT].channels = 1;
	auto isSilent = [&]() {
		drum.step();
		bool silent = m->activeSlot() == -1;
		drum.run(0.3f);
		return silent && drum.hits == 0;
	};
	m->update();
	drum.step();
	drum.hits = 0;
	m->clickPad(3);
	CHECK(!isSilent() && drum.hits == 0 && m->getSelectedPad() == 3);
	m->clickPad(1);
	CHECK(isSilent() && m->getSelectedPad() == 3);
	m->params[M::PAD_PARAM + 2].setValue(1);
	CHECK(isSilent() && m->getSelectedPad() == 3);
	m->params[M::PAD_PARAM + 2].setValue(0);
	m->removeTakes({3}); // the selected one
	m->update();
	drum.step();
	m->inputs[M::TRIG_INPUT].voltages[0] = 5;
	CHECK(isSilent());
	m->inputs[M::TRIG_INPUT].voltages[0] = 0;
	// Without the last take, they hit the drum again.
	m->removeTakes({0});
	m->update();
	m->clickPad(1);
	CHECK(!isSilent() && drum.hits == 1);
	m->bringBack();
	CHECK(m->getTakes().size() == 1 && m->getTake(0) == takes[0]);
	drum.capture();
	const std::vector<TakePtr> newer = takesOf(m);

	// Not while recording.
	m->pressCapture();
	m->removeTakes({0});
	m->pressCapture();
	drum.finish();
	CHECK(takesOf(m) == newer);
}

static void testShowingWhileRecording() {
	M* m = newModule(10);
	Drum drum{m};
	connect(m, true, false);
	m->setLayers(3);
	auto shown = [&]() {
		std::vector<TakePtr> takes;
		for (int i = 0; i < SLOTS; i++) takes.push_back(m->getShownTake(i));
		return takes;
	};
	/** Records until this hit has started. */
	auto runToHit = [&](int hit) {
		drum.hits = 0;
		for (int i = 0; drum.hits < hit; i++) {
			CHECK(i < 1000);
			drum.run(0.01f);
		}
		m->update();
	};
	m->pressCapture();
	runToHit(1);
	CHECK(m->countNewTakes() == 0 && !m->getShownTake(0));
	runToHit(1);
	TakePtr first = m->getShownTake(0);
	CHECK(m->countNewTakes() == 1 && first && near(first->peak, 5) && !m->getShownTake(1));
	CHECK(m->getTakes().empty()); // none are kept before the recording is done
	drum.finish();
	CHECK(m->getTakes().size() == 3 && m->getTake(0) == first && shown() == takesOf(m) && m->countNewTakes() == 0);

	// The ones from before stay until theirs is there, and all come back after canceling.
	std::vector<TakePtr> before = takesOf(m);
	m->pressCapture();
	runToHit(3);
	CHECK(m->countNewTakes() == 2 && m->getShownTake(0) != before[0] && m->getShownTake(1) != before[1] && m->getShownTake(2) == before[2]);
	m->pressCapture();
	drum.finish();
	CHECK(shown() == before && takesOf(m) == before && m->countNewTakes() == 0);

	// So they do if a later hit makes no sound.
	m->pressCapture();
	runToHit(2);
	drum.gain = 0;
	drum.volts = 0;
	drum.finish();
	CHECK(m->getStatus().warns && shown() == before);

	// One take again dims nothing.
	drum.gain = 0.5f;
	m->retake(1);
	runToHit(1);
	CHECK(m->countNewTakes() == 0 && shown() == before);
	drum.finish();
	CHECK(m->getTake(1) != before[1] && shown() == takesOf(m));
}

static void testTriggerInput() {
	M* m = newModule(8);
	Drum drum{m};
	typedef std::vector<float> Volts;
	connect(m, true, false);
	m->inputs[M::TRIG_INPUT].channels = 1;
	auto setTrigger = [&](float volts) { m->inputs[M::TRIG_INPUT].voltages[0] = volts; };
	/** Sends a trigger, and returns the pad it plays. */
	auto trigger = [&]() {
		m->update();
		drum.velocities.clear();
		drum.step();
		setTrigger(5);
		drum.step();
		int slot = m->activeSlot();
		drum.run(0.3f); // held, but it is only one trigger
		CHECK(m->activeSlot() == -1 && drum.velocities.size() <= 1);
		setTrigger(0);
		drum.step();
		return slot;
	};
	// Empty pads hit the drum. The first one is selected at first.
	CHECK(m->getSelectedPad() == 0 && trigger() == 0 && drum.velocities == Volts{10});
	m->setMode(M::VELOCITY);
	m->setLayers(3);
	m->setSoftestVolts(2);
	CHECK(trigger() == 0 && drum.velocities == Volts{2});
	m->clickPad(1);
	drum.run(0.3f);
	CHECK(m->getSelectedPad() == 1 && trigger() == 1 && drum.velocities == Volts{6});
	m->clickPad(5); // not used, so it can't be selected
	CHECK(m->getSelectedPad() == 1);
	m->clickPad(2);
	drum.run(0.3f);
	m->setLayers(2);
	CHECK(m->getSelectedPad() == 2 && trigger() == -1 && drum.velocities.empty());
	m->setLayers(3);
	CHECK(trigger() == 2 && drum.velocities == Volts{10});

	// A recording has the drum for itself.
	drum.velocities.clear();
	m->pressCapture();
	drum.run(0.1f);
	setTrigger(5);
	m->clickPad(0);
	drum.finish();
	setTrigger(0);
	CHECK((drum.velocities == Volts{2, 6, 10}) && m->getSelectedPad() == 2);

	// Now it plays the takes, the newest one, and the drum stays silent.
	CHECK(trigger() == 2 && drum.velocities.empty());
	std::weak_ptr<const Take> oldest = m->getTake(2);
	m->pressPlayAll();
	drum.step();
	CHECK(m->isPlayingAll());
	setTrigger(5);
	drum.step();
	CHECK(!m->isPlayingAll() && m->activeSlot() == 2);
	setTrigger(0);
	drum.capture();
	drum.capture();
	for (int i = 0; i < 2; i++) {
		m->update();
		drum.step();
	}
	m->update();
	CHECK(oldest.expired() && trigger() == 2 && drum.velocities.empty());
	m->clear();
	CHECK(trigger() == 2 && drum.velocities == Volts{10});
	m->bringBack();
	CHECK(trigger() == 2 && drum.velocities.empty());

	// Nothing plays while bypassed, or because the cable is high afterwards.
	setTrigger(5);
	m->processBypass(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	CHECK(m->activeSlot() == -1);
	drum.step();
	CHECK(m->activeSlot() == -1);

	// The patch keeps the selected pad, and it plays before the panel is shown.
	json_t* json = m->dataToJson();
	auto* copy = new M;
	copy->id = 9;
	copy->model = modelCapture;
	copy->dataFromJson(json);
	copy->onAdd(engine::Module::AddEvent());
	copy->inputs[M::TRIG_INPUT].channels = 1;
	copy->process(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	copy->inputs[M::TRIG_INPUT].voltages[0] = 5;
	copy->process(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	CHECK(copy->getSelectedPad() == 2 && copy->activeSlot() == 2);
	copy->dataFromJson(json_loads("{\"selectedPad\": 8}", 0, NULL));
	CHECK(copy->getSelectedPad() == 0);
	m->onReset(engine::Module::ResetEvent());
	CHECK(m->getSelectedPad() == 0);
}

/** A MIDI button mapped to a pad does what a click on it does. */
static void testMidiButtons() {
	M* m = newModule(10);
	Drum drum{m};
	connect(m, true, false);
	m->setMode(M::VELOCITY);
	m->setLayers(3);
	m->setSoftestVolts(2);
	auto set = [&](int pad, float value) { m->params[M::PAD_PARAM + pad].setValue(value); };
	/** Presses and releases it. Returns the pad that plays, or -1. */
	auto press = [&](int pad, float value = 1) {
		m->update();
		drum.step();
		drum.velocities.clear();
		set(pad, value);
		drum.step();
		int slot = m->activeSlot();
		drum.run(0.3f); // held, but it is only one press
		CHECK(m->activeSlot() == -1 && drum.velocities.size() <= 1);
		set(pad, 0);
		drum.step();
		return slot;
	};
	typedef std::vector<float> Volts;
	// Empty pads hit the drum, however softly the button was pressed.
	CHECK(press(1) == 1 && m->getSelectedPad() == 1 && drum.velocities == Volts{6});
	CHECK(press(2, 0.1f) == 2 && m->getSelectedPad() == 2 && drum.velocities == Volts{10});
	CHECK(press(5) == -1 && m->getSelectedPad() == 2 && drum.velocities.empty()); // not used

	// A recording has the drum for itself.
	drum.velocities.clear();
	m->pressCapture();
	drum.run(0.1f);
	set(0, 1);
	drum.finish();
	set(0, 0);
	CHECK((drum.velocities == Volts{2, 6, 10}) && m->getSelectedPad() == 2);

	// Takes play, and TRIG IN then plays the same pad.
	for (int i : {0, 2, 1}) CHECK(press(i) == i && m->getSelectedPad() == i && drum.velocities.empty());
	m->inputs[M::TRIG_INPUT].channels = 1;
	m->inputs[M::TRIG_INPUT].voltages[0] = 0;
	drum.step();
	m->inputs[M::TRIG_INPUT].voltages[0] = 5;
	drum.step();
	CHECK(m->activeSlot() == 1);
	drum.run(0.3f);

	// Nothing plays because a button is still down after a bypass.
	set(0, 1);
	m->processBypass(engine::Module::ProcessArgs{RATE, 1 / RATE, 0});
	drum.step();
	CHECK(m->activeSlot() == -1);
	set(0, 0);
	m->clear();
	CHECK(press(0) == 0 && drum.velocities == Volts{2});
}

static Take readTake(const std::string& path) {
	Take take;
	CHECK(readWav(path, take));
	return take;
}

static void testFiles(const std::string& folder) {
	auto take = std::make_shared<Take>();
	take->channels = 2;
	take->rate = 44100;
	take->samples = {0, 0.5f, -2, 1.25f, 4, -0.001f, 0.3f, 0};
	take->measure();
	std::string path = folder + "/test.wav";
	CHECK(writeWav(path, *take, WavFormat::FLOAT_32, 1));
	Take read = readTake(path);
	CHECK(read.samples == take->samples && read.channels == 2 && read.rate == 44100 && read.peak == 4);
	CHECK(writeWav(path, *take, WavFormat::PCM_24, 0.25f));
	read = readTake(path);
	for (size_t i = 0; i < read.samples.size(); i++) CHECK(near(read.samples[i], take->samples[i] / 4, 2e-7f));
	CHECK(system::getFileSize(path) == 44 + 8 * 3);
	CHECK(!writeWav(folder + "/missing/test.wav", *take, WavFormat::PCM_24, 1) && !readWav(folder + "/missing.wav", read));
	for (const char* junk : {"", "RIFF", "RIFFxxxxWAVEfmt and then nothing of any use whatever"}) {
		std::ofstream(path) << junk;
		CHECK(!readWav(path, read));
	}

	CHECK(cleanName("  Snare / Rim: \"1\"?  ") == "snare_rim_1" && cleanName("..") == "" && cleanName("") == "" && cleanName("../up") == "up");
	CHECK(cleanName("Größe") == "größe" && cleanName("con") == "con_" && cleanName("LPT1") == "lpt1_" && cleanName("Conga.") == "conga" && cleanName("Low _ Tom-2") == "low_tom-2");
	CHECK(string::UTF8Length(cleanName(std::string(100, 'a'))) == 60);

	const std::string TOP = folder + "/new/deep", ROOT = TOP + "/misc"; // these names have no code
	std::vector<TakePtr> three = {take, take, take}, two = {take, take}, one = {take};
	auto names = [&](const std::string& path) {
		std::vector<std::string> names;
		for (const std::string& entry : system::getEntries(path)) names.push_back(system::getFilename(entry));
		std::sort(names.begin(), names.end());
		return names;
	};
	typedef std::vector<std::string> Names;
	std::string as = "untouched";
	/** Saves, and returns the new folder's name in misc. */
	auto save = [&](const std::string& name, const std::vector<TakePtr>& takes, bool byVelocity) {
		std::string savedAs;
		CHECK(saveSound(TOP, name, takes, byVelocity, savedAs) == SaveResult::SAVED && savedAs.substr(0, 5) == "misc/");
		return savedAs.substr(5);
	};
	CHECK(saveSound(TOP, " ", three, false, as) == SaveResult::NO_NAME && saveSound(TOP, "Kick", {}, false, as) == SaveResult::NO_TAKES);
	CHECK(as == "untouched" && !system::exists(TOP));

	// The first and the next, counted for each kind.
	CHECK(save("Kick", three, false) == "kick-m-1" && save("kick", two, false) == "kick-m-2" && save("Kick", three, true) == "kick-v-1" && save("Kick", two, true) == "kick-v-2");
	CHECK((names(ROOT) == Names{"kick-m-1", "kick-m-2", "kick-v-1", "kick-v-2"}));
	CHECK((names(ROOT + "/kick-m-1") == Names{"kick-1-m-1.wav", "kick-1-m-2.wav", "kick-1-m-3.wav"}) && (names(ROOT + "/kick-m-2") == Names{"kick-2-m-1.wav", "kick-2-m-2.wav"}));
	CHECK((names(ROOT + "/kick-v-1") == Names{"kick-1-v-1.wav", "kick-1-v-2.wav", "kick-1-v-3.wav"}) && (names(ROOT + "/kick-v-2") == Names{"kick-2-v-1.wav", "kick-2-v-2.wav"}));
	CHECK(near(readTake(ROOT + "/kick-m-1/kick-1-m-1.wav").peak, std::pow(10.f, -1 / 20.f), 1e-6f));

	// Gaps stay. Upper case counts, and so do zeros in front.
	system::createDirectories(ROOT + "/Kick-M-7");
	CHECK(save("Kick", two, false) == "kick-m-8" && save("Kick", two, true) == "kick-v-3");
	system::createDirectories(ROOT + "/KICK-V-010");
	CHECK(save("Kick", two, true) == "kick-v-11" && save("Kick", two, false) == "kick-m-9");

	// Names that only look alike don't count.
	for (const char* name : {"rim", "rim-", "rim-v", "rim-v-", "rim-m", "rim-m-", "rim-12", "rim-hard-3", "rim-3-old", "rim-3b", "rim-3.5", "rim--4", "rim 5", "rim_6", "a-rim-7", "rimshot-8", "rim-99999999999999999999", ".rim-9"})
		system::createDirectories(ROOT + "/" + name);
	CHECK(save("Rim", two, false) == "rim-m-1" && save("Rim", two, true) == "rim-v-1");
	// A number that was typed stays.
	CHECK(save("Rim-3", two, false) == "rim-3-m-1" && save("Rim-3", two, true) == "rim-3-v-1" && (names(ROOT + "/rim-3-v-1") == Names{"rim-3-1-v-1.wav", "rim-3-1-v-2.wav"}));
	// Two names that clean up to the same one are the same sound.
	CHECK(save("Ultra-Perc Snare", two, false) == "ultra-perc_snare-m-1" && save("ultra-perc  SNARE", two, false) == "ultra-perc_snare-m-2");

	// Other things don't count, but they are in the way. So is a link to nowhere.
	std::ofstream(ROOT + "/clap-m-5") << "mine";
	std::ofstream(ROOT + "/Clap-m-1") << "mine";
	CHECK(symlink("nowhere", (ROOT + "/clap-m-2").c_str()) == 0);
	CHECK(save("Clap", two, false) == "clap-m-3" && save("Clap", two, false) == "clap-m-4" && save("Clap", two, false) == "clap-m-6");
	CHECK(system::getFileSize(ROOT + "/clap-m-5") == 4 && system::getFileSize(ROOT + "/Clap-m-1") == 4);

	// Left by a crash while saving.
	system::createDirectories(ROOT + "/.tom.new");
	std::ofstream(ROOT + "/.tom.new/tom-1-8.wav") << "half";
	CHECK(save("Tom", two, false) == "tom-m-1" && (names(ROOT + "/tom-m-1") == Names{"tom-1-m-1.wav", "tom-1-m-2.wav"}) && !system::exists(ROOT + "/.tom.new"));

	// Failures leave nothing behind, and change nothing.
	Names before = names(ROOT);
	as = "untouched";
	CHECK(saveSound(ROOT + "/clap-m-5", "Kick", two, false, as) == SaveResult::FAILED);
	CHECK(chmod(ROOT.c_str(), 0555) == 0);
	CHECK(saveSound(TOP, "Kick", three, false, as) == SaveResult::FAILED && saveSound(TOP, "Snare", three, true, as) == SaveResult::FAILED);
	CHECK(chmod(ROOT.c_str(), 0755) == 0);
	CHECK(as == "untouched" && names(ROOT) == before && names(ROOT + "/kick-m-1").size() == 3);

	// A single take goes into the folder for its drum, whatever the mode.
	for (const char* code : {"bd", "sd", "ss", "cp", "lt", "mt", "ht", "ch", "oh", "cy", "pc"}) CHECK(drumFolder(std::string("up-") + code) == code);
	CHECK(drumFolder("ultra-perc_ss") == "ss" && drumFolder("up-ss-hard") == "ss" && drumFolder("bd") == "bd" && drumFolder("cy-bd") == "bd");
	CHECK(drumFolder("kick") == "misc" && drumFolder("up-ss2") == "misc" && drumFolder("bass") == "misc" && drumFolder("misc") == "misc");
	const std::string SINGLES = folder + "/singles/deep";
	auto saveOne = [&](const std::string& name, bool byVelocity = false) {
		std::string savedAs;
		CHECK(saveSound(SINGLES, name, one, byVelocity, savedAs) == SaveResult::SAVED);
		CHECK(near(readTake(SINGLES + "/" + savedAs).peak, std::pow(10.f, -1 / 20.f), 1e-6f));
		return savedAs;
	};
	CHECK(saveOne("up-ss") == "ss/up-ss.wav" && saveOne("UP SS") == "ss/up_ss.wav" && saveOne("Up-SS", true) == "ss/up-ss-2.wav" && saveOne("up-ss") == "ss/up-ss-3.wav");
	CHECK(saveOne("up-sd") == "sd/up-sd.wav" && saveOne("Conga") == "misc/conga.wav" && saveOne("conga") == "misc/conga-2.wav");
	CHECK((names(SINGLES) == Names{"misc", "sd", "ss"}) && (names(SINGLES + "/ss") == Names{"up-ss-2.wav", "up-ss-3.wav", "up-ss.wav", "up_ss.wav"}));
	// Upper case counts, gaps stay, and names that only look alike don't count.
	std::ofstream(SINGLES + "/ss/UP-SS-7.WAV") << "mine";
	std::ofstream(SINGLES + "/ss/up-ss-9.txt") << "mine";
	std::ofstream(SINGLES + "/ss/up-ss-hard-9.wav") << "mine";
	CHECK(saveOne("up-ss") == "ss/up-ss-8.wav" && system::getFileSize(SINGLES + "/ss/UP-SS-7.WAV") == 4);
	// A number that was typed stays.
	CHECK(saveOne("up-ss-3") == "ss/up-ss-3-2.wav" && saveOne("up-ss-20") == "ss/up-ss-20.wav" && saveOne("up-ss") == "ss/up-ss-21.wav");
	// One that ends in -1, from version 2.5.38 or 2.5.39, is not in the way.
	system::createDirectories(SINGLES + "/lt");
	std::ofstream(SINGLES + "/lt/up-lt-1.wav") << "mine";
	CHECK(saveOne("up-lt") == "lt/up-lt.wav" && saveOne("up-lt") == "lt/up-lt-2.wav" && system::getFileSize(SINGLES + "/lt/up-lt-1.wav") == 4);
	// Several takes get a folder beside these. Neither gets the other's name.
	auto saveSet = [&](const std::string& name, bool byVelocity) {
		std::string savedAs;
		CHECK(saveSound(SINGLES, name, two, byVelocity, savedAs) == SaveResult::SAVED && system::isDirectory(SINGLES + "/" + savedAs));
		return savedAs;
	};
	CHECK(saveSet("alia-bd-hard", true) == "bd/alia-bd-hard-v-1" && saveSet("Alia-BD-Hard", true) == "bd/alia-bd-hard-v-2" && saveSet("alia-bd-hard", false) == "bd/alia-bd-hard-m-1");
	CHECK((names(SINGLES + "/bd/alia-bd-hard-v-2") == Names{"alia-bd-hard-2-v-1.wav", "alia-bd-hard-2-v-2.wav"}));
	CHECK(saveOne("alia-sd") == "sd/alia-sd.wav" && saveOne("alia-sd") == "sd/alia-sd-2.wav");
	// Each kind has its own count, whatever the others have.
	CHECK(saveSet("alia-sd", false) == "sd/alia-sd-m-1" && saveSet("alia-sd", false) == "sd/alia-sd-m-2" && saveSet("alia-sd", true) == "sd/alia-sd-v-1");
	CHECK((names(SINGLES + "/sd/alia-sd-m-2") == Names{"alia-sd-2-m-1.wav", "alia-sd-2-m-2.wav"}) && saveOne("alia-sd") == "sd/alia-sd-3.wav");
	// Only a name that looks like the other kind's is in the way.
	std::ofstream(SINGLES + "/sd/ALIA-SD-M-3.WAV") << "mine";
	CHECK(saveSet("alia-sd", false) == "sd/alia-sd-m-4" && saveOne("alia-sd-v") == "sd/alia-sd-v.wav" && saveOne("alia-sd-v") == "sd/alia-sd-v-2.wav" && saveSet("alia-sd", true) == "sd/alia-sd-v-3");
	// Folders from an older version, without the letter, don't count for sets.
	system::createDirectories(SINGLES + "/oh/up-oh-1");
	CHECK(saveSet("up-oh", false) == "oh/up-oh-m-1" && saveOne("up-oh") == "oh/up-oh.wav");
	// Sets that an older version saved outside of the drums' folders don't count.
	system::createDirectories(SINGLES + "/up-cp-v-4");
	CHECK(saveSet("up-cp", true) == "cp/up-cp-v-1");
	// Left by a crash while saving the other kind.
	system::createDirectories(SINGLES + "/ht/.up-ht.new");
	CHECK(saveOne("up-ht") == "ht/up-ht.wav" && !system::exists(SINGLES + "/ht/.up-ht.new"));
	// Failures leave no files behind.
	before = names(SINGLES + "/ss");
	CHECK(chmod((SINGLES + "/ss").c_str(), 0555) == 0);
	CHECK(saveSound(SINGLES, "up-ss", one, false, as) == SaveResult::FAILED && saveSound(SINGLES, "up-ss", two, false, as) == SaveResult::FAILED);
	CHECK(chmod((SINGLES + "/ss").c_str(), 0755) == 0);
	CHECK(as == "untouched" && names(SINGLES + "/ss") == before);
	std::ofstream(SINGLES + "/cy") << "mine";
	CHECK(saveSound(SINGLES, "up-cy", one, false, as) == SaveResult::FAILED && as == "untouched" && system::getFileSize(SINGLES + "/cy") == 4);

	const std::string DEFAULT = "/Music/Magpie/one-shots", made = defaultFolder();
	CHECK(made.size() > DEFAULT.size() && made.substr(made.size() - DEFAULT.size()) == DEFAULT);
}

static void testSaving(const std::string& folder) {
	M* m = newModule(3);
	Drum drum{m};
	connect(m, true, false);
	CHECK(m->save() == SaveResult::NO_NAME);
	m->setFolder(folder + "/sounds");
	m->editText(M::NAME_TEXT, "Tom: low");
	CHECK(m->save() == SaveResult::NO_TAKES && m->getStatus().warns);
	m->setLayers(3);
	m->setMode(M::VELOCITY);
	drum.capture();
	const std::string SOUNDS = folder + "/sounds";
	auto saves = [&](const std::string& as) {
		return m->save() == SaveResult::SAVED && m->getStatus().text == "Saved " + as && !m->getStatus().warns && system::isDirectory(m->getFolder() + "/" + as);
	};
	auto isSavedAs = [&](M* m, const std::string& as) {
		size_t before = system::getEntries(m->getFolder() + "/misc").size();
		return m->save() == SaveResult::ALREADY_SAVED && m->getStatus().text == "Already saved as " + as && !m->getStatus().warns
			&& system::getEntries(m->getFolder() + "/misc").size() == before;
	};
	CHECK(saves("misc/tom_low-v-1"));
	for (int i = 1; i <= 3; i++) {
		Take take = readTake(string::f("%s/misc/tom_low-v-1/tom_low-1-v-%d.wav", SOUNDS.c_str(), i));
		CHECK(near(take.peak, 0.8913f) && take.rate == APP->engine->getSampleRate() && take.channels == 1);
	}
	// Saving again makes no copy, even with other settings for the next recording.
	m->setLayers(2);
	CHECK(m->getStatus().text == "3 takes, saved");
	m->setMode(M::VARIATION);
	CHECK(isSavedAs(m, "misc/tom_low-v-1"));
	// One take again is a new sound, named for how the takes were recorded.
	m->retake(0);
	drum.finish();
	CHECK(m->getStatus().text == "3 takes, not saved yet" && saves("misc/tom_low-v-2") && isSavedAs(m, "misc/tom_low-v-2"));
	// The takes from before were saved too.
	m->bringBack();
	CHECK(isSavedAs(m, "misc/tom_low-v-1"));
	m->bringBack();
	CHECK(isSavedAs(m, "misc/tom_low-v-2"));
	// So is a new recording, of the other kind here.
	m->setLayers(3);
	drum.capture();
	CHECK(m->getStatus().text == "3 takes, not saved yet" && saves("misc/tom_low-m-1") && system::isFile(SOUNDS + "/misc/tom_low-m-1/tom_low-1-m-3.wav"));
	// A new name, and another folder. A name that gives the same files is the same.
	m->editText(M::NAME_TEXT, "TOM low");
	CHECK(isSavedAs(m, "misc/tom_low-m-1"));
	m->editText(M::NAME_TEXT, "Conga");
	CHECK(saves("misc/conga-m-1") && isSavedAs(m, "misc/conga-m-1"));
	m->setFolder(folder + "/elsewhere");
	CHECK(saves("misc/conga-m-1") && isSavedAs(m, "misc/conga-m-1"));
	// The saved folder is gone.
	system::removeRecursively(folder + "/elsewhere/misc/conga-m-1");
	CHECK(saves("misc/conga-m-1"));
	// A save that fails says so, and the next one works.
	m->editText(M::NAME_TEXT, "Tom: low");
	CHECK(chmod((m->getFolder() + "/misc").c_str(), 0555) == 0);
	CHECK(m->save() == SaveResult::FAILED && m->getStatus().warns);
	CHECK(chmod((m->getFolder() + "/misc").c_str(), 0755) == 0);
	CHECK(saves("misc/tom_low-m-1"));
	m->setFolder(SOUNDS);
	m->bringBack();
	CHECK(isSavedAs(m, "misc/tom_low-v-2"));

	// The patch remembers it. Rack's autosave calls no onSave(), so the takes have to
	// be in the storage by now.
	json_t* savedJson = m->toJson();
	auto load = [&](json_t* json) {
		system::removeRecursively(system::join(APP->patch->autosavePath, "modules/4"));
		system::copy(system::join(APP->patch->autosavePath, "modules/3"), system::join(APP->patch->autosavePath, "modules/4"));
		auto* loaded = new M;
		loaded->id = 4;
		loaded->model = modelCapture;
		loaded->fromJson(json);
		loaded->onAdd(engine::Module::AddEvent());
		return loaded;
	};
	M* reopened = load(savedJson);
	for (int i = 0; i < 3; i++) CHECK(reopened->getTake(i)->samples == m->getTake(i)->samples);
	CHECK(reopened->getTakes().size() == 3 && reopened->getStatus().text == "3 takes, saved" && isSavedAs(reopened, "misc/tom_low-v-2"));
	// Versions before 2.4.8 didn't say where, so it makes a new one.
	for (const char* key : {"savedIn", "savedName", "savedAs"}) json_object_del(json_object_get(savedJson, "data"), key);
	reopened = load(savedJson);
	CHECK(reopened->getStatus().text == "3 takes, saved" && reopened->save() == SaveResult::SAVED && reopened->getStatus().text == "Saved misc/tom_low-v-3");
	m->retake(0);
	drum.finish();

	// A patch keeps the takes, and everything set in the menu.
	m->setSilenceDb(-50);
	m->setLongestSeconds(20);
	m->setSoftestVolts(0.5f);
	json_t* json = m->toJson();
	m->onSave(engine::Module::SaveEvent());
	system::copy(system::join(APP->patch->autosavePath, "modules/3"), system::join(APP->patch->autosavePath, "modules/4"));
	auto* copy = new M;
	copy->id = 4;
	copy->model = modelCapture;
	copy->fromJson(json);
	copy->onAdd(engine::Module::AddEvent());
	CHECK(copy->getText(M::NAME_TEXT) == "Tom: low" && copy->getFolder() == m->getFolder() && copy->getLayers() == 3 && copy->getMode() == M::VARIATION);
	copy->setFolder(folder + "/copy");
	CHECK(copy->save() == SaveResult::SAVED && system::isFile(folder + "/copy/misc/tom_low-v-1/tom_low-1-v-3.wav"));
	CHECK(copy->getSilenceDb() == -50 && copy->getLongestSeconds() == 20 && copy->getSoftestVolts() == 0.5f && m->getStatus().text == "3 takes, not saved yet");
	for (int i = 0; i < 3; i++) CHECK(copy->getTake(i)->samples == m->getTake(i)->samples && copy->getTake(i)->rate == m->getTake(i)->rate && near(copy->getTake(i)->velocity, 0.1f + 4.95f * i));
	// 2.4.0 saved no velocities, and had the hardest hit first.
	json_object_del(json_object_get(json, "data"), "velocities");
	json_object_del(json_object_get(json, "data"), "takesByVelocity");
	m->setMode(M::VELOCITY);
	json_object_set_new(json, "params", json_object_get(m->toJson(), "params"));
	auto* old = new M;
	old->id = 4;
	old->model = modelCapture;
	old->fromJson(json);
	old->onAdd(engine::Module::AddEvent());
	CHECK(old->getTake(0)->velocity == 10 && near(old->getTake(1)->velocity, 5.25f) && near(old->getTake(2)->velocity, 0.5f));
	old->setFolder(folder + "/old");
	CHECK(old->save() == SaveResult::SAVED && system::isFile(folder + "/old/misc/tom_low-v-1/tom_low-1-v-1.wav"));
	// A failure is told once, and saving the patch tries again.
	const std::string STORAGE = system::join(APP->patch->autosavePath, "modules/3");
	CHECK(system::removeRecursively(STORAGE) > 0);
	std::ofstream(STORAGE) << "in the way";
	m->retake(0);
	drum.finish();
	CHECK(m->getStatus().warns && m->getStatus().text == "Couldn't keep the takes in the patch");
	CHECK(system::remove(STORAGE));
	m->update();
	CHECK(!system::exists(STORAGE));
	m->onSave(engine::Module::SaveEvent());
	CHECK(system::getEntries(STORAGE).size() == 3);
	// Written only when something changed, and takes that are gone go there too.
	std::string file = system::join(APP->patch->autosavePath, "modules/3/take-1.wav");
	CHECK(system::remove(file));
	m->onSave(engine::Module::SaveEvent());
	CHECK(!system::exists(file));
	m->onReset(engine::Module::ResetEvent());
	m->update();
	CHECK(system::getEntries(system::join(APP->patch->autosavePath, "modules/3")).empty());

	copy->dataFromJson(json_loads("{\"name\": 3, \"folder\": [], \"silenceDb\": 5, \"longestSeconds\": -1, \"softestVolts\": 0}", 0, NULL));
	CHECK(copy->getText(M::NAME_TEXT) == "Tom: low" && copy->getSilenceDb() == -50 && copy->getLongestSeconds() == 20 && copy->getSoftestVolts() == 0.5f);
}

static void testDraggingOut(const std::string& folder) {
	typedef std::vector<std::string> Paths;
	M* m = newModule(6);
	Drum drum{m};
	connect(m, true, false);
	const std::string SOUNDS = folder + "/dragged";
	m->setFolder(SOUNDS);
	CHECK(m->getFiles({0}).empty() && (m->getFiles({0, 1, 2}).empty()) && !system::exists(SOUNDS));
	m->setLayers(3);
	m->setMode(M::VELOCITY);
	m->pressCapture();
	CHECK(m->getFiles({0}).empty());
	drum.finish();

	// It saves first, even without a name, and then only once.
	Paths all = {SOUNDS + "/misc/untitled-v-1/untitled-1-v-1.wav", SOUNDS + "/misc/untitled-v-1/untitled-1-v-2.wav", SOUNDS + "/misc/untitled-v-1/untitled-1-v-3.wav"};
	CHECK(m->getFiles({1}) == Paths{all[1]} && m->getStatus().text == "Saved misc/untitled-v-1");
	CHECK((m->getFiles({0, 1, 2}) == all) && (m->getFiles({0, 2, 5}) == Paths{all[0], all[2]}) && m->getFiles({2}) == Paths{all[2]} && m->getFiles({3}).empty());
	for (int i = 0; i < 3; i++) CHECK(readTake(all[i]).frames() == m->getTake(i)->frames());
	CHECK(system::getEntries(SOUNDS).size() == 1 && m->save() == SaveResult::NO_NAME);

	// A name makes it a new sound, which SAVE and dragging share.
	m->editText(M::NAME_TEXT, "Low Tom");
	CHECK(m->save() == SaveResult::SAVED && m->getFiles({0}) == Paths{SOUNDS + "/misc/low_tom-v-1/low_tom-1-v-1.wav"});
	CHECK(m->save() == SaveResult::ALREADY_SAVED && system::getEntries(SOUNDS + "/misc").size() == 2);
	// A file that is gone, although its folder isn't.
	CHECK(system::remove(SOUNDS + "/misc/low_tom-v-1/low_tom-1-v-2.wav"));
	CHECK(m->getFiles({1}) == Paths{SOUNDS + "/misc/low_tom-v-2/low_tom-2-v-2.wav"} && system::isFile(SOUNDS + "/misc/low_tom-v-2/low_tom-2-v-2.wav"));
	// Variations, and a new take.
	m->setMode(M::VARIATION);
	drum.capture();
	CHECK(m->getFiles({2}) == Paths{SOUNDS + "/misc/low_tom-m-1/low_tom-1-m-3.wav"});
	m->retake(2);
	drum.finish();
	CHECK(m->getFiles({2}) == Paths{SOUNDS + "/misc/low_tom-m-2/low_tom-2-m-3.wav"});

	// Removing a take makes the rest a new sound. What was saved stays.
	m->removeTakes({0});
	CHECK(m->getFiles({2}) == Paths{SOUNDS + "/misc/low_tom-m-3/low_tom-3-m-2.wav"} && system::getEntries(SOUNDS + "/misc/low_tom-m-3").size() == 2);
	CHECK(system::getEntries(SOUNDS + "/misc/low_tom-m-2").size() == 3);

	// A single take is a file in its drum's folder, for SAVE and dragging alike.
	m->setLayers(1);
	drum.capture();
	CHECK(m->getFiles({0}) == Paths{SOUNDS + "/misc/low_tom.wav"});
	m->editText(M::NAME_TEXT, "up-ss");
	CHECK(m->save() == SaveResult::SAVED && m->getStatus().text == "Saved ss/up-ss.wav" && m->getFiles({0}) == Paths{SOUNDS + "/ss/up-ss.wav"});
	CHECK(m->save() == SaveResult::ALREADY_SAVED && m->getStatus().text == "Already saved as ss/up-ss.wav");
	CHECK(system::remove(SOUNDS + "/ss/up-ss.wav") && m->save() == SaveResult::SAVED && system::isFile(SOUNDS + "/ss/up-ss.wav"));
	m->retake(0);
	drum.finish();
	CHECK(m->getFiles({0}) == Paths{SOUNDS + "/ss/up-ss-2.wav"});
	// One that an older version saved in its own folder is saved again, sorted.
	system::createDirectories(SOUNDS + "/up-ss-1");
	json_t* patch = m->toJson();
	json_object_set_new(json_object_get(patch, "data"), "savedAs", json_string("up-ss-1"));
	system::copy(system::join(APP->patch->autosavePath, "modules/6"), system::join(APP->patch->autosavePath, "modules/11"));
	auto* reopened = new M;
	reopened->id = 11;
	reopened->model = modelCapture;
	reopened->fromJson(patch);
	reopened->onAdd(engine::Module::AddEvent());
	CHECK(reopened->getTakes().size() == 1 && reopened->save() == SaveResult::SAVED && reopened->getStatus().text == "Saved ss/up-ss-3.wav");
	m->setLayers(3);

	// A set from an older version is still found, outside of the drums' folders and without the m.
	drum.capture();
	m->editText(M::NAME_TEXT, "low tom");
	CHECK(m->save() == SaveResult::SAVED && m->getStatus().text == "Saved misc/low_tom-m-4");
	CHECK(system::rename(SOUNDS + "/misc/low_tom-m-4", SOUNDS + "/low_tom-5"));
	for (std::string i : {"1", "2", "3"}) CHECK(system::rename(SOUNDS + "/low_tom-5/low_tom-4-m-" + i + ".wav", SOUNDS + "/low_tom-5/low_tom-5-" + i + ".wav"));
	patch = m->toJson();
	json_object_set_new(json_object_get(patch, "data"), "savedAs", json_string("low_tom-5"));
	system::removeRecursively(system::join(APP->patch->autosavePath, "modules/11"));
	system::copy(system::join(APP->patch->autosavePath, "modules/6"), system::join(APP->patch->autosavePath, "modules/11"));
	reopened = new M;
	reopened->id = 11;
	reopened->model = modelCapture;
	reopened->fromJson(patch);
	reopened->onAdd(engine::Module::AddEvent());
	CHECK(reopened->save() == SaveResult::ALREADY_SAVED && reopened->getFiles({1}) == Paths{SOUNDS + "/low_tom-5/low_tom-5-2.wav"});

	// A save that fails gives nothing to drag.
	drum.capture();
	CHECK(chmod((SOUNDS + "/misc").c_str(), 0555) == 0);
	CHECK((m->getFiles({0, 1, 2}).empty()) && m->getStatus().warns);
	CHECK(chmod((SOUNDS + "/misc").c_str(), 0755) == 0);
}

/** Space does what a click on the selected pad does, with the mouse anywhere over the
module. The keys go through Rack's own dispatch. */
static void testSpace(M* m, app::ModuleWidget* widget, Drum& drum) {
	widget::Widget root; // stands for the rack
	root.addChild(widget);
	APP->event->rootWidget = &root;
	const math::Vec PAD(91, 137), KEY(99, 252), EMPTY(5, 375), OUTSIDE(500, 100);
	auto key = [&](math::Vec pos, int action, int mods = 0) { return APP->event->handleKey(pos, GLFW_KEY_SPACE, 0, action, mods); };
	/** The pad that plays, or -1. */
	auto playing = [&]() {
		drum.step();
		int slot = m->activeSlot();
		drum.run(0.3f);
		CHECK(m->activeSlot() == -1);
		return slot;
	};
	playing();
	auto* name = widget->getFirstDescendantOfType<ui::TextField>();
	CHECK(name && m->getTakes().size() == 3);

	for (bool empty : {false, true}) {
		if (empty) m->clear();
		m->clickPad(1);
		CHECK(playing() == 1);
		for (math::Vec pos : {PAD, KEY, EMPTY}) {
			drum.hits = 0;
			CHECK(key(pos, GLFW_PRESS) && playing() == 1);
			// Held down it repeats, which plays nothing more, but goes nowhere else either.
			CHECK(key(pos, GLFW_REPEAT) && playing() == -1);
			key(pos, GLFW_RELEASE);
			CHECK(playing() == -1 && drum.hits == (empty ? 1 : 0));
			CHECK(!key(pos, GLFW_PRESS, GLFW_MOD_SHIFT) && playing() == -1);
		}
		CHECK(!key(OUTSIDE, GLFW_PRESS) && playing() == -1);

		// While the name is edited, it types.
		name->setText("a");
		name->cursor = name->selection = 1;
		APP->event->setSelectedWidget(name);
		CHECK(key(EMPTY, GLFW_PRESS) && APP->event->handleText(EMPTY, ' ') && name->text == "a " && playing() == -1);
		APP->event->setSelectedWidget(NULL);
		CHECK(key(EMPTY, GLFW_PRESS) && name->text == "a " && playing() == 1);
	}

	// A recording has the drum for itself.
	m->pressCapture();
	drum.hits = 0;
	CHECK(key(EMPTY, GLFW_PRESS));
	drum.finish();
	CHECK(drum.hits == m->getLayers());
	APP->event->rootWidget = NULL;
	root.removeChild(widget);
}

/** Delete removes takes instead of the module, also while it is held down. */
static void testDelete(M* m, app::ModuleWidget* widget, Drum& drum, Selection& selection) {
	widget::Widget root; // stands for the rack
	root.addChild(widget);
	APP->event->rootWidget = &root;
	const math::Vec EMPTY(5, 375);
	auto key = [&](int key, int action) { return APP->event->handleKey(EMPTY, key, 0, action, 0); };
	typedef std::vector<int> Slots;
	auto left = [&]() {
		widget->step();
		Slots slots;
		for (int i = 0; i < SLOTS; i++)
			if (m->getTake(i)) slots.push_back(i);
		return slots;
	};
	m->setLayers(5);
	drum.capture();
	drum.run(0.3f);
	CHECK((left() == Slots{0, 1, 2, 3, 4}));
	m->clickPad(1);
	drum.run(0.3f);

	// The chosen takes go, and not the selected pad's. Holding the key does nothing more.
	selection.clear();
	selection.toggle(2);
	selection.toggle(3);
	CHECK(key(GLFW_KEY_BACKSPACE, GLFW_PRESS) && (left() == Slots{0, 1, 4}) && selection.slots().empty());
	CHECK(key(GLFW_KEY_BACKSPACE, GLFW_REPEAT) && (left() == Slots{0, 1, 4}));
	key(GLFW_KEY_BACKSPACE, GLFW_RELEASE);

	// Without a choice, the selected pad's goes, and holding the key keeps the module.
	CHECK(key(GLFW_KEY_DELETE, GLFW_PRESS) && (left() == Slots{0, 4}) && m->getSelectedPad() == 1);
	CHECK(key(GLFW_KEY_DELETE, GLFW_REPEAT) && (left() == Slots{0, 4}));
	key(GLFW_KEY_DELETE, GLFW_RELEASE);
	m->bringBack();
	CHECK((left() == Slots{0, 1, 4}));

	// While the name is edited, the key is the text's.
	auto* name = widget->getFirstDescendantOfType<ui::TextField>();
	name->setText("ab");
	name->cursor = name->selection = 2;
	selection.toggle(0);
	APP->event->setSelectedWidget(name);
	CHECK(key(GLFW_KEY_BACKSPACE, GLFW_PRESS) && name->text == "a" && (left() == Slots{0, 1, 4}));
	APP->event->setSelectedWidget(NULL);

	// During a recording it changes nothing, and the module stays too.
	m->pressCapture();
	CHECK(m->isRecording() && key(GLFW_KEY_BACKSPACE, GLFW_PRESS) && m->isRecording() && (left() == Slots{0, 1, 4}));
	m->pressCapture();
	drum.finish();
	APP->event->rootWidget = NULL;
	root.removeChild(widget);
}

static void testPanel() {
	delete modelCapture->createModuleWidget(NULL); // as the module browser does
	M* m = newModule(5);
	app::ModuleWidget* widget = modelCapture->createModuleWidget(m);
	CHECK(widget->box.size.x == 240 && widget->getInputs().size() == 3 && widget->getOutputs().size() == 4);
	// These need Rack's window in every step.
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children))
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);
	Drum drum{m};
	connect(m, true, false);
	auto click = [&](float x, float y, int mods = 0) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(x, y);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		e.mods = mods;
		widget->Widget::onButton(e); // ModuleWidget's own needs a rack
		// The release, as Rack tells it to what was pressed.
		if (context.target) context.target->onDragStart(widget::Widget::DragStartEvent());
		if (context.target) context.target->onDragEnd(widget::Widget::DragEndEvent());
		widget->step();
	};
	click(20, 67);
	click(20, 67);
	CHECK(m->getLayers() == 2);
	click(80, 67);
	CHECK(m->getLayers() == 3);
	auto clickName = [&](M::Mode mode) {
		const standard::Rect r = modeswitch::area(capturelayout::MODE_SWITCH, mode == M::VELOCITY);
		click(r.x + r.w / 2, r.y + r.h / 2);
	};
	clickName(M::VELOCITY);
	CHECK(m->getMode() == M::VELOCITY);
	clickName(M::VARIATION);
	CHECK(m->getMode() == M::VARIATION);
	// The switch between the names: each press is the other mode, as one undo step.
	const math::Vec middle(capturelayout::MODE_SWITCH.x, capturelayout::MODE_SWITCH.y);
	app::ParamWidget* modeSwitch = widget->getParam(M::MODE_PARAM);
	CHECK(modeSwitch && modeSwitch->box.getCenter().minus(middle).norm() < 0.1f);
	for (M::Mode mode : {M::VELOCITY, M::VARIATION, M::VELOCITY}) {
		const M::Mode before = m->getMode();
		const int steps = APP->history->actionIndex;
		click(middle.x, middle.y);
		CHECK(m->getMode() == mode && APP->history->actionIndex == steps + 1);
		APP->history->undo();
		CHECK(m->getMode() == before);
		APP->history->redo();
		CHECK(m->getMode() == mode);
	}
	// A double-click doesn't reset it, as it would for Rack's own switches.
	const int steps = APP->history->actionIndex;
	modeSwitch->onDoubleClick(widget::Widget::DoubleClickEvent());
	CHECK(m->getMode() == M::VELOCITY && APP->history->actionIndex == steps);
	clickName(M::VARIATION);
	click(50, 252);
	CHECK(m->isRecording());
	// While it records, the mode stays.
	const int recordingSteps = APP->history->actionIndex;
	click(middle.x, middle.y);
	clickName(M::VELOCITY);
	CHECK(m->isRecording() && m->getMode() == M::VARIATION && APP->history->actionIndex == recordingSteps);
	drum.finish();
	CHECK(m->getTakes().size() == 3);
	click(91, 137);
	drum.step();
	CHECK(m->activeSlot() == 1);
	click(99, 252);
	drum.step();
	CHECK(m->isPlayingAll());
	click(99, 252);
	drum.step();
	CHECK(!m->isPlayingAll());

	// Choosing takes plays nothing.
	CaptureScreen* screen = nullptr;
	for (widget::Widget* child : widget->children)
		if (auto* display = dynamic_cast<ScreenWidget<CaptureScreen>*>(child)) screen = &display->screen;
	CHECK(screen);
	typedef std::vector<int> Slots;
	auto chosen = [&]() { return screen->selection.slots(); };
	auto silent = [&]() { drum.step(); return m->activeSlot() == -1; };
	auto slotX = [](int slot) { return 34 + 57.f * slot; };
	click(slotX(0), 137, RACK_MOD_CTRL);
	click(slotX(2), 137, RACK_MOD_CTRL);
	CHECK(chosen() == (Slots{0, 2}) && silent());
	click(slotX(0), 137, RACK_MOD_CTRL);
	CHECK(chosen() == Slots{2} && silent());
	click(slotX(2), 137, RACK_MOD_CTRL);
	CHECK(chosen().empty() && silent());
	click(slotX(3), 137, GLFW_MOD_SHIFT); // there is no take
	CHECK(chosen().empty() && silent());
	click(slotX(2), 137, GLFW_MOD_SHIFT);
	click(slotX(0), 137, GLFW_MOD_SHIFT);
	CHECK(chosen() == (Slots{0, 1, 2}) && silent());
	// A plain click plays, also a chosen take, and ends the choice. It starts a range.
	click(slotX(1), 137);
	drum.step();
	CHECK(chosen().empty() && m->activeSlot() == 1);
	drum.run(0.3f);
	click(slotX(2), 137, GLFW_MOD_SHIFT);
	CHECK(chosen() == (Slots{1, 2}) && silent());
	// A new take isn't the one that was chosen.
	m->retake(1);
	drum.finish();
	widget->step();
	CHECK(chosen() == Slots{2});
	// CLEAR, and then the empty slots hit the drum.
	click(153, 252);
	CHECK(m->getTakes().empty() && chosen().empty());
	drum.hits = 0;
	click(slotX(1), 137, RACK_MOD_CTRL);
	click(slotX(1), 137, GLFW_MOD_SHIFT);
	drum.run(0.2f);
	CHECK(drum.hits == 0);
	CHECK(m->getSelectedPad() == 1 && screen->selectedPad == 1);
	click(slotX(0), 137);
	drum.run(0.2f);
	CHECK(m->getSelectedPad() == 0 && screen->selectedPad == 0);
	CHECK(drum.hits == 1 && !m->isRecording() && chosen().empty());
	// What modules such as MIDI-CAT learn: the pad of a plain click.
	for (int i = 0; i < SLOTS; i++) {
		app::ParamWidget* pad = widget->getParam(M::PAD_PARAM + i);
		CHECK(pad && pad->getParamQuantity()->name == string::f("Pad %d", i + 1));
		const math::Vec center = pad->box.getCenter();
		APP->scene->rack->setTouchedParam(NULL);
		click(center.x, center.y, RACK_MOD_CTRL);
		CHECK(!APP->scene->rack->getTouchedParam());
		click(center.x, center.y);
		CHECK(APP->scene->rack->getTouchedParam() == pad);
	}
	drum.run(0.3f);
	m->bringBack();
	click(206, 252);
	CHECK(m->getStatus().text == "Type a name at the top first");
	testSpace(m, widget, drum);
	testDelete(m, widget, drum, screen->selection);
}

int main() {
	const char* temp = getenv("TMPDIR");
	std::string base = temp ? temp : "/tmp";
	if (base.back() == '/') base.pop_back(); // as macOS sets it
	base += "/capture-test-XXXXXX";
	CHECK(mkdtemp(&base[0]));
	asset::userDir = base;
	asset::systemDir = "/Applications/VCV Rack 2 Pro.app/Contents/Resources"; // for the size of Rack's own switch

	contextSet(new Context);
	APP->engine = new engine::Engine;
	APP->engine->setSampleRate(RATE);
	APP->history = new history::State;
	APP->event = new widget::EventState;
	APP->patch = new patch::Manager;
	APP->patch->autosavePath = base + "/autosave";
	pluginInstance = new Plugin;
	pluginInstance->path = ".";
	pluginInstance->slug = "Magpie";
	pluginInstance->addModel(modelCapture);
	rack::plugin::plugins.push_back(pluginInstance);

	testRecording();
	testPlaying();
	testHittingAndClearing();
	testRemovingTakes();
	testShowingWhileRecording();
	testTriggerInput();
	testMidiButtons();
	testFiles(base);
	testSaving(base);
	testDraggingOut(base);
	APP->scene = new app::Scene; // where Rack notes the control clicked last
	testPanel();
	system::removeRecursively(base);
	printf("capture module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
