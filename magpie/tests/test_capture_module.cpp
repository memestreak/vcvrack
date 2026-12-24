// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real Capture module, its files and its panel, without Rack running.
#include <fstream>
#include <patch.hpp>
#include <sys/stat.h>
#include <unistd.h>
#include "CaptureModule.hpp"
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

	const std::string ROOT = folder + "/new/deep";
	std::vector<TakePtr> three = {take, take, take}, one = {take};
	auto names = [&](const std::string& path) {
		std::vector<std::string> names;
		for (const std::string& entry : system::getEntries(path)) names.push_back(system::getFilename(entry));
		std::sort(names.begin(), names.end());
		return names;
	};
	typedef std::vector<std::string> Names;
	CHECK(saveSound(ROOT, " ", three, false, false) == SaveResult::NO_NAME && saveSound(ROOT, "Kick", {}, false, false) == SaveResult::NO_TAKES);
	CHECK(saveSound(ROOT, "Kick", three, false, false) == SaveResult::SAVED);
	CHECK((names(ROOT) == Names{"kick"}) && (names(ROOT + "/kick") == Names{"kick-1.wav", "kick-2.wav", "kick-3.wav"}));
	CHECK(near(readTake(ROOT + "/kick/kick-1.wav").peak, std::pow(10.f, -1 / 20.f), 1e-6f));
	// Not replaced without asking. Then its old takes all go, and other files stay.
	std::ofstream(ROOT + "/kick/notes.txt") << "mine";
	std::ofstream(ROOT + "/kick/kick-1-old.wav") << "mine";
	CHECK(saveSound(ROOT, "Kick", one, false, false) == SaveResult::EXISTS && names(ROOT + "/kick").size() == 5);
	CHECK(saveSound(ROOT, "Kick", one, false, true) == SaveResult::SAVED);
	CHECK((names(ROOT) == Names{"kick"}) && (names(ROOT + "/kick") == Names{"kick-1-old.wav", "kick-1.wav", "notes.txt"}));
	// After a crash between the last two renames, the old sound is back.
	CHECK(system::rename(ROOT + "/kick", ROOT + "/.kick.old"));
	CHECK(saveSound(ROOT, "Kick", three, false, false) == SaveResult::EXISTS && (names(ROOT) == Names{"kick"}));
	// Failures leave nothing behind, and the old sound alone.
	std::ofstream(ROOT + "/file") << "x";
	CHECK(saveSound(ROOT + "/file", "Kick", one, false, true) == SaveResult::FAILED && saveSound(ROOT, "file", one, false, true) == SaveResult::FAILED);
	CHECK(chmod(ROOT.c_str(), 0555) == 0);
	CHECK(saveSound(ROOT, "Kick", three, false, true) == SaveResult::FAILED && saveSound(ROOT, "Snare", three, false, true) == SaveResult::FAILED);
	CHECK(chmod(ROOT.c_str(), 0755) == 0);
	CHECK((names(ROOT) == Names{"file", "kick"}) && names(ROOT + "/kick").size() == 3);

	// Two names that give the same files are the same sound.
	CHECK(saveSound(ROOT, "Ultra-Perc Snare", three, false, false) == SaveResult::SAVED);
	CHECK((names(ROOT + "/ultra-perc_snare") == Names{"ultra-perc_snare-1.wav", "ultra-perc_snare-2.wav", "ultra-perc_snare-3.wav"}));
	CHECK(saveSound(ROOT, "ultra-perc  SNARE", one, false, false) == SaveResult::EXISTS);
	// Takes that differ by velocity have names of their own, and both kinds can stay.
	CHECK(saveSound(ROOT, "Clap", three, false, false) == SaveResult::SAVED && saveSound(ROOT, "Clap", three, true, false) == SaveResult::SAVED);
	CHECK((names(ROOT + "/clap") == Names{"clap-1.wav", "clap-2.wav", "clap-3.wav", "clap-v-1.wav", "clap-v-2.wav", "clap-v-3.wav"}));
	CHECK(saveSound(ROOT, "Clap", one, true, false) == SaveResult::EXISTS && saveSound(ROOT, "Clap", one, true, true) == SaveResult::SAVED);
	CHECK((names(ROOT + "/clap") == Names{"clap-1.wav", "clap-2.wav", "clap-3.wav", "clap-v-1.wav"}));
	const std::string DEFAULT = "/Music/Magpie/one-shots", made = defaultFolder();
	CHECK(made.size() > DEFAULT.size() && made.substr(made.size() - DEFAULT.size()) == DEFAULT);
	// Takes with the names of older versions stay, in this folder or another.
	for (const char* name : {"rim-1", "Low Tom"}) {
		system::createDirectories(ROOT + "/" + name);
		std::ofstream(ROOT + "/" + name + "/" + name + " 1.wav") << "old";
	}
	CHECK(saveSound(ROOT, "rim-1", one, false, false) == SaveResult::SAVED && (names(ROOT + "/rim-1") == Names{"rim-1 1.wav", "rim-1-1.wav"}));
	CHECK(saveSound(ROOT, "rim-1", one, true, true) == SaveResult::SAVED && (names(ROOT + "/rim-1") == Names{"rim-1 1.wav", "rim-1-1.wav", "rim-1-v-1.wav"}));
	CHECK(saveSound(ROOT, "Low Tom", one, false, false) == SaveResult::SAVED && (names(ROOT + "/Low Tom") == Names{"Low Tom 1.wav"}) && (names(ROOT + "/low_tom") == Names{"low_tom-1.wav"}));
}

static void testSaving(const std::string& folder) {
	M* m = newModule(3);
	Drum drum{m};
	connect(m, true, false);
	CHECK(m->save(false) == SaveResult::NO_NAME);
	m->setFolder(folder + "/sounds");
	m->editText(M::NAME_TEXT, "Tom: low");
	CHECK(m->save(false) == SaveResult::NO_TAKES && m->getStatus().warns);
	m->setLayers(3);
	m->setMode(M::VELOCITY);
	drum.capture();
	CHECK(m->save(false) == SaveResult::SAVED && m->getStatus().text == "Saved 3 takes as tom_low");
	for (int i = 1; i <= 3; i++) {
		Take take = readTake(string::f("%s/sounds/tom_low/tom_low-v-%d.wav", folder.c_str(), i));
		CHECK(near(take.peak, 0.8913f) && take.rate == APP->engine->getSampleRate() && take.channels == 1);
	}
	CHECK(m->save(false) == SaveResult::EXISTS && m->getStatus().warns && m->save(true) == SaveResult::SAVED);
	m->setLayers(2);
	CHECK(m->getStatus().text == "3 takes, saved");
	CHECK(m->save(true) == SaveResult::SAVED && system::getEntries(folder + "/sounds/tom_low").size() == 3);
	// The names are for how the takes were recorded, whatever the panel says by now.
	m->setLayers(3);
	m->setMode(M::VARIATION);
	m->retake(0);
	drum.finish();
	CHECK(m->getStatus().text == "3 takes, not saved yet" && m->save(false) == SaveResult::EXISTS);
	drum.capture();
	CHECK(m->save(false) == SaveResult::SAVED && system::isFile(folder + "/sounds/tom_low/tom_low-3.wav"));
	CHECK(system::getEntries(folder + "/sounds/tom_low").size() == 6);
	m->bringBack();
	CHECK(m->save(false) == SaveResult::EXISTS && m->save(true) == SaveResult::SAVED);
	CHECK(system::getEntries(folder + "/sounds/tom_low").size() == 6);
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
	CHECK(copy->save(false) == SaveResult::SAVED && system::isFile(folder + "/copy/tom_low/tom_low-v-3.wav"));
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
	CHECK(old->save(false) == SaveResult::SAVED && system::isFile(folder + "/old/tom_low/tom_low-v-1.wav"));
	// Written only when something changed, and takes that are gone go there too.
	std::string file = system::join(APP->patch->autosavePath, "modules/3/take-1.wav");
	CHECK(system::remove(file));
	m->onSave(engine::Module::SaveEvent());
	CHECK(!system::exists(file));
	m->onReset(engine::Module::ResetEvent());
	m->onSave(engine::Module::SaveEvent());
	CHECK(system::getEntries(system::join(APP->patch->autosavePath, "modules/3")).empty());

	copy->dataFromJson(json_loads("{\"name\": 3, \"folder\": [], \"silenceDb\": 5, \"longestSeconds\": -1, \"softestVolts\": 0}", 0, NULL));
	CHECK(copy->getText(M::NAME_TEXT) == "Tom: low" && copy->getSilenceDb() == -50 && copy->getLongestSeconds() == 20 && copy->getSoftestVolts() == 0.5f);
}

static void testPanel() {
	delete modelCapture->createModuleWidget(NULL); // as the module browser does
	M* m = newModule(5);
	app::ModuleWidget* widget = modelCapture->createModuleWidget(m);
	CHECK(widget->box.size.x == 240 && widget->getInputs().size() == 2 && widget->getOutputs().size() == 4);
	// These need Rack's window in every step.
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children))
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);
	Drum drum{m};
	connect(m, true, false);
	auto click = [&](float x, float y) {
		widget::EventContext context;
		widget::Widget::ButtonEvent e;
		e.context = &context;
		e.pos = math::Vec(x, y);
		e.button = GLFW_MOUSE_BUTTON_LEFT;
		e.action = GLFW_PRESS;
		widget->Widget::onButton(e); // ModuleWidget's own needs a rack
		widget->step();
	};
	click(20, 67);
	click(20, 67);
	CHECK(m->getLayers() == 2);
	click(80, 67);
	CHECK(m->getLayers() == 3);
	click(200, 67);
	CHECK(m->getMode() == M::VELOCITY);
	click(136, 67);
	CHECK(m->getMode() == M::VARIATION);
	click(50, 252);
	CHECK(m->isRecording());
	drum.finish();
	CHECK(m->getTakes().size() == 3);
	click(91, 137);
	drum.step();
	CHECK(m->activeSlot() == 1);
	click(136, 252);
	drum.step();
	CHECK(m->isPlayingAll());
	click(136, 252);
	drum.step();
	CHECK(!m->isPlayingAll());
	click(206, 252);
	CHECK(m->getStatus().text == "Type a name at the top first");
}

int main() {
	const char* temp = getenv("TMPDIR");
	std::string base = std::string(temp ? temp : "/tmp") + "/capture-test-XXXXXX";
	CHECK(mkdtemp(&base[0]));
	asset::userDir = base;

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
	testFiles(base);
	testSaving(base);
	testPanel();
	system::removeRecursively(base);
	printf("capture module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
