// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// The real module on a simulated audio device, without Rack or hardware.
#include <deque>
#include <unistd.h>
#include "Cv8Module.hpp"
#include "check.hpp"

using namespace rack;
Plugin* pluginInstance = nullptr;
extern Model* modelCv8;
typedef Cv8Module M;

static bool near(float a, float b, float by = 0.001f) { return std::fabs(a - b) <= by; }

/** Plays the hardware: every output comes back on the same input, through
converters with the ES-10's levels when `converters` is on. */
struct FakeDevice : audio::Device {
	int channels, blockSize = 64;
	float rate = 48000;
	bool converters = false;
	std::vector<float> in, out;

	FakeDevice(int channels) : channels(channels) {}
	std::string getName() override { return "Fake"; }
	int getNumInputs() override { return channels; }
	int getNumOutputs() override { return channels; }
	float getSampleRate() override { return rate; }
	int getBlockSize() override { return blockSize; }

	void block() {
		const float GUARD = 1234.f;
		in.resize(channels * blockSize);
		out.assign(channels * blockSize + 32, GUARD);
		processBuffer(in.data(), channels, out.data(), channels, blockSize);
		// Nothing may be written past the end.
		for (int i = 0; i < 32; i++) CHECK(out[channels * blockSize + i] == GUARD);
		for (int i = 0; i < channels * blockSize; i++) {
			CHECK(std::fabs(out[i]) <= 1.f);
			in[i] = converters ? (out[i] * 11.f - 0.03f) / 12.f + 0.004f : out[i];
		}
	}
	float sent(int channel, int frame = -1) { return out[(frame < 0 ? blockSize - 1 : frame) * channels + channel]; }
	void run(int blocks) { for (int i = 0; i < blocks; i++) block(); }
};

struct FakeDriver : audio::Driver {
	std::string name;
	FakeDevice device;
	int defaultId;
	FakeDriver(std::string name, int channels, int defaultId) : name(name), device(channels), defaultId(defaultId) {}
	std::string getName() override { return name; }
	std::vector<int> getDeviceIds() override { return {0}; }
	int getDefaultDeviceId() override { return defaultId; }
	std::string getDeviceName(int) override { return "Fake"; }
	int getDeviceNumInputs(int) override { return device.channels; }
	int getDeviceNumOutputs(int) override { return device.channels; }
	audio::Device* subscribe(int, audio::Port* port) override { device.subscribe(port); return &device; }
	void unsubscribe(int, audio::Port* port) override { device.unsubscribe(port); }
};

/** Another module that sends to the same device. */
struct OtherPort : audio::Port {
	void processOutput(float* output, int stride, int frames) override {
		for (int i = 0; i < frames; i++)
			for (int c = 0; c < getNumOutputs(); c++) output[i * stride + c] = 0.25f;
	}
};

int main() {
	const char* temp = getenv("TMPDIR");
	std::string made = std::string(temp ? temp : "/tmp") + "/cv8-test-XXXXXX";
	CHECK(mkdtemp(&made[0]));
	asset::userDir = made;

	Context* context = new Context;
	contextSet(context);
	context->engine = new engine::Engine;
	context->history = new history::State;
	context->event = new widget::EventState;
	auto* hardware = new FakeDriver("Fake Audio", 20, -1);
	auto* daw = new FakeDriver("DAW", 16, 0);
	audio::addDriver(100, hardware);
	audio::addDriver(101, daw);
	FakeDevice& device = hardware->device;
	engine::Engine* engine = context->engine;

	auto* m = new M;
	m->id = 7;
	engine->addModule(m);
	auto input = [&](int i, std::vector<float> volts) {
		m->inputs[M::TO_INPUT + i].channels = volts.size();
		for (size_t c = 0; c < 16; c++) m->inputs[M::TO_INPUT + i].voltages[c] = c < volts.size() ? volts[c] : 0.f;
	};
	for (int i = 0; i < 8; i++) m->outputs[M::FROM_OUTPUT + i].channels = 1;
	auto output = [&](int i) { return m->outputs[M::FROM_OUTPUT + i].getVoltage(); };

	// Starts on 13-20 with no device, and saved patches rely on these numbers.
	CHECK(m->port.getStart().out == 12 && m->port.getStart().in == 12 && m->port.getDeviceId() == -1);
	CHECK(M::TO_INPUT == 0 && M::INPUTS_LEN == 8 && M::FROM_OUTPUT == 0 && M::OUTPUTS_LEN == 8);

	// Each input goes to its own channel, 13 to 20, and comes back on its output.
	m->port.setDeviceId(0);
	for (int i = 0; i < 8; i++) input(i, {i - 3.5f});
	device.run(20);
	CHECK(m->port.isMaster() && engine->getSampleRate() == 48000);
	for (int c = 0; c < 20; c++) CHECK(device.sent(c) == (c < 12 ? 0.f : (c - 12 - 3.5f) / 10.f));
	for (int i = 0; i < 8; i++) CHECK(near(output(i), i - 3.5f, 1e-5f));
	// Lights: red for positive, blue for negative.
	CHECK(m->lights[M::TO_LIGHT].getBrightness() == 0.f && m->lights[M::TO_LIGHT + 1].getBrightness() > 0.5f);
	CHECK(m->lights[M::FROM_LIGHT + 14].getBrightness() > 0.5f && m->lights[M::FROM_LIGHT + 15].getBrightness() == 0.f);

	// Cables with several channels are added up. An unpatched jack sends 0 V.
	input(0, {1, 2, 3});
	input(1, {});
	device.run(4);
	CHECK(near(device.sent(12), 0.6f, 1e-6f) && device.sent(13) == 0.f);
	// 10 V is full scale without the clip light. More is held there and lights it.
	input(0, {10});
	input(2, {-13});
	device.run(20);
	CHECK(device.sent(12) == 1.f && device.sent(14) == -1.f);
	CHECK(m->lights[M::CLIP_LIGHT].getBrightness() == 0.f && m->lights[M::CLIP_LIGHT + 2].getBrightness() == 1.f);
	input(2, {0});
	device.run(48000 / 64);
	CHECK(m->lights[M::CLIP_LIGHT + 2].getBrightness() == 0.f);

	// Gates stay clean when the rates match: every sample is either low or high.
	int edges = 0;
	float last = 0;
	input(0, {0});
	device.run(4);
	for (int block = 0; block < 200; block++) {
		input(0, {block % 10 < 5 ? 10.f : 0.f});
		device.block();
		for (int f = 0; f < device.blockSize; f++) {
			float s = device.sent(12, f);
			CHECK(s == 0.f || s == 1.f);
			edges += s != last;
			last = s;
		}
	}
	CHECK(edges == 40);

	// Different start channels, also ones where fewer than 8 or none are left.
	for (int i = 0; i < 8; i++) input(i, {1.f + i});
	for (int start : {0, 5, 12, 13, 19, 20, 100}) {
		m->port.setStart(Cv8Port::Start(start, start));
		device.run(20);
		int active = cv8::activeChannels(20, start);
		CHECK(m->port.activeOut == active && m->port.activeIn == active);
		for (int c = 0; c < 20; c++)
			CHECK(near(device.sent(c), c >= start && c < start + active ? (1 + c - start) / 10.f : 0.f, 1e-6f));
		for (int i = 0; i < 8; i++) CHECK(near(output(i), i < active ? 1.f + i : 0.f, 1e-5f));
	}
	m->port.setStart(Cv8Port::Start(0, 12)); // out and in apart
	device.run(20);
	CHECK(near(device.sent(0), 0.1f, 1e-6f) && device.sent(12) == 0.f && output(0) == 0.f);
	m->port.setStart(Cv8Port::Start(12, 12));

	// Beside another module on the same device.
	OtherPort other;
	other.setDriverId(100);
	other.setDeviceId(0);
	other.outputOffset = other.inputOffset = 0;
	device.run(20);
	CHECK(!m->port.hasOverlap() && device.sent(0) == 0.25f && near(device.sent(12), 0.1f, 1e-6f));
	other.outputOffset = 8;
	CHECK(m->port.hasOverlap());
	other.setDeviceId(-1);
	CHECK(!m->port.hasOverlap());

	// Another rate: resampled, still the right voltage, and never past full scale.
	settings::sampleRate = 44100;
	engine->setSuggestedSampleRate(48000);
	input(0, {5});
	device.run(400);
	CHECK(engine->getSampleRate() == 44100 && near(device.sent(12), 0.5f) && near(output(0), 5, 0.01f));
	for (int block = 0; block < 100; block++) {
		input(0, {block % 2 ? 10.f : -10.f});
		device.block(); // checks that every sample is within full scale
	}
	settings::sampleRate = 0;
	device.run(20);
	CHECK(engine->getSampleRate() == 48000);

	// Calibrating the outputs with a meter on the simulated jack.
	device.converters = true;
	auto jackVolts = [&](int i) { return device.sent(12 + i) * 11.f - 0.03f; };
	input(0, {3});
	device.run(20);
	CHECK(near(jackVolts(0), 3.27f));
	for (int i = 0; i < 8; i++) {
		m->sendRaw(i, 0);
		device.run(20);
		float low = jackVolts(i);
		m->sendRaw(i, 5);
		device.run(20);
		CHECK(near(device.sent(12 + i), 0.5f, 1e-6f));
		cv8::Calibration c;
		CHECK(cv8::fitOutput(low, jackVolts(i), c) == cv8::Fit::OK);
		m->setCalibration(M::TO, i, c);
	}
	m->stopRaw();
	for (float v : {-10.f, -1.f, 0.f, 0.5f, 5.f, 10.f}) {
		input(0, {v});
		device.run(20);
		CHECK(near(jackVolts(0), v));
	}
	// Unpatched, a channel sends digital silence, calibrated or not.
	input(0, {});
	device.run(20);
	for (int f = 0; f < 64; f++) CHECK(device.sent(12, f) == 0.f);
	engine->bypassModule(m, true);
	device.run(20);
	CHECK(device.sent(12) == 0.f);
	engine->bypassModule(m, false);
	// Patched, a jack is at a true 0 V when sent 0 V, bypassed or starved.
	input(0, {5});
	input(1, {});
	engine->bypassModule(m, true);
	device.run(20);
	CHECK(near(jackVolts(0), 0) && output(0) == 0.f);
	engine->bypassModule(m, false);
	device.run(20);
	CHECK(near(jackVolts(0), 5));
	auto* idle = new M; // another master, which never runs the engine
	idle->id = 8;
	engine->addModule(idle);
	engine->setMasterModule(idle);
	device.run(5);
	for (int f = 0; f < 64; f++) CHECK(near(device.sent(12, f) * 11.f - 0.03f, 0) && device.sent(13, f) == 0.f);
	engine->setMasterModule(m);
	engine->removeModule(idle);
	delete idle;

	// Then the inputs calibrate themselves through the cable. Channel 2 has nothing
	// patched in Rack, which must not matter.
	auto finish = [&](M::Result& result) {
		for (int i = 0; i < 48000 * 4 / 64; i++) {
			device.block();
			if (m->takeResult(result)) return true;
		}
		return false;
	};
	M::Result result;
	for (int i = 0; i < 8; i++) {
		CHECK(m->startTest(M::Test::CALIBRATE, i) && !m->startTest(M::Test::CALIBRATE, i));
		CHECK(finish(result) && result.channel == i && result.fit == cv8::Fit::OK && !m->isTesting());
	}
	for (float v : {-10.f, -0.1f, 0.f, 5.f, 10.f}) {
		input(3, {v});
		device.run(20);
		CHECK(near(output(3), v));
	}
	// Block in, block out: 64 samples through a simulated device with no delay.
	CHECK(m->startTest(M::Test::LATENCY, 2) && finish(result));
	CHECK(near(result.latencySeconds, 64 / 48000.f, 1.5f / 48000));
	// No cable: refused, and the old calibration stays.
	cv8::Calibration kept = m->getCalibration(M::FROM, 0);
	m->port.setStart(Cv8Port::Start(0, 12));
	CHECK(m->startTest(M::Test::CALIBRATE, 0) && finish(result) && result.fit == cv8::Fit::NO_SIGNAL);
	CHECK(m->getCalibration(M::FROM, 0).gain == kept.gain);
	m->port.setStart(Cv8Port::Start(12, 12));

	// Everything is saved and comes back.
	m->port.setStart(Cv8Port::Start(10, 12));
	json_t* saved = m->dataToJson();
	auto* copy = new M;
	copy->id = 9;
	CHECK(copy->getCalibration(M::TO, 0).isDefault());
	copy->dataFromJson(saved);
	CHECK(copy->port.getStart().out == 10 && copy->port.getStart().in == 12 && copy->port.outputOffset == 10);
	CHECK(copy->port.getDriverId() == 100 && copy->port.getDeviceId() == 0);
	for (int i = 0; i < 8; i++)
		for (M::Direction d : {M::TO, M::FROM}) {
			CHECK(copy->getCalibration(d, i).gain == m->getCalibration(d, i).gain);
			CHECK(copy->getCalibration(d, i).offset == m->getCalibration(d, i).offset);
		}
	// Initialize closes the device and goes back to 13, but keeps calibration.
	copy->onReset(engine::Module::ResetEvent());
	CHECK(copy->port.getStart().out == 12 && copy->port.getDeviceId() == -1 && !copy->getCalibration(M::TO, 0).isDefault());
	// A DAW starts at 1, and hardware is still where it was afterwards.
	copy->port.setStart(Cv8Port::Start(4, 4));
	copy->port.selectDriver(101);
	CHECK(copy->port.isDaw() && copy->port.outputOffset == 0 && copy->port.inputOffset == 0 && copy->port.getDeviceId() == 0);
	copy->port.selectDriver(100);
	CHECK(copy->port.outputOffset == 4);
	// Saved nonsense is ignored.
	json_t* bad = json_loads("{\"toCalibration\": [{\"gain\": 50, \"offset\": 0}, 3], \"hardwareStart\": {\"out\": -9, \"in\": \"x\"}, \"audio\": 5}", 0, NULL);
	copy->dataFromJson(bad);
	CHECK(copy->getCalibration(M::TO, 0).gain == m->getCalibration(M::TO, 0).gain && copy->port.getStart().out == 0 && copy->port.getStart().in == 12);

	// Defaults for new modules, kept in the user folder.
	CHECK(m->saveDefaults() && system::isFile(made + "/Magpie/cv-8.json"));
	auto* fresh = new M;
	CHECK(fresh->getCalibration(M::FROM, 7).gain == m->getCalibration(M::FROM, 7).gain && fresh->port.getStart().out == 12);
	fresh->resetCalibration();
	CHECK(fresh->getCalibration(M::FROM, 7).isDefault() && fresh->getCalibration(M::TO, 0).isDefault());
	delete fresh;
	delete copy;

	// The real panel, with its lights, menus and status line, but no window.
	pluginInstance = new Plugin;
	pluginInstance->path = ".";
	pluginInstance->slug = "Magpie";
	delete modelCv8->createModuleWidget(NULL); // as the module browser does
	m->model = modelCv8;
	app::ModuleWidget* widget = modelCv8->createModuleWidget(m);
	CHECK(widget->box.size.x == 180 && widget->getInputs().size() == 8 && widget->getOutputs().size() == 8);
	// These need Rack's window in every step.
	for (widget::Widget* child : std::list<widget::Widget*>(widget->children))
		if (dynamic_cast<app::SvgPanel*>(child) || dynamic_cast<app::PortWidget*>(child)) widget->removeChild(child);
	widget->step();
	CHECK(m->startTest(M::Test::LATENCY, 2));
	for (int i = 0; i < 48000 * 2 / 64; i++) device.block();
	widget->step();
	CHECK(!m->isTesting() && !m->takeResult(result)); // the panel took it
	ui::Menu menu;
	widget->appendContextMenu(&menu);
	int submenus = 0;
	for (widget::Widget* child : menu.children)
		if (auto* item = dynamic_cast<ui::MenuItem*>(child))
			if (ui::Menu* sub = item->createChildMenu()) {
				CHECK(sub->children.size() >= 8);
				submenus++;
				delete sub;
			}
	CHECK(submenus == 6);
	system::removeRecursively(made);

	printf("cv8 module: %d checks passed\n", checks);
	fflush(stdout);
	_Exit(0);
}
