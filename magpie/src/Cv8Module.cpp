// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "Cv8Module.hpp"

using namespace rack;
using namespace cv8;

static const char* const CALIBRATION_KEYS[2] = {"toCalibration", "fromCalibration"};
static constexpr float CLIP_SECONDS = 0.25f;

Cv8Module::Cv8Module() : port(this) {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	for (int i = 0; i < CHANNELS; i++) {
		configInput(TO_INPUT + i, string::f("To device %d", i + 1));
		configOutput(FROM_OUTPUT + i, string::f("From device %d", i + 1));
		configLight(TO_LIGHT + 2 * i, string::f("To device %d: red positive, blue negative", i + 1));
		configLight(FROM_LIGHT + 2 * i, string::f("From device %d: red positive, blue negative", i + 1));
		configLight(CLIP_LIGHT + i, string::f("To device %d clipped", i + 1));
	}
	lightDivider.setDivision(32);
	resetCalibration();
	loadDefaults();
	port.selectDriver(-1);
}

Cv8Module::~Cv8Module() {
	// Before the port goes away, so that the device thread can't still be in it.
	port.setDeviceId(-1);
}

////////////////////
// The engine
////////////////////

void Cv8Module::setLights(int first, float volts, float dt) {
	// The square root makes small voltages visible. Under 10 mV is just offset.
	float level = std::fabs(volts) < 0.01f ? 0.f : std::sqrt(std::min(std::fabs(volts) / FULL_SCALE_VOLTS, 1.f));
	lights[first].setBrightnessSmooth(volts > 0 ? level : 0.f, dt);
	lights[first + 1].setBrightnessSmooth(volts < 0 ? level : 0.f, dt);
}

void Cv8Module::finishTest() {
	calibrator.running = latency.running = false;
	testing = false;
	testDone = true;
}

void Cv8Module::runTest(bool received, const float* raw, float dt) {
	if (testRequested.exchange(false)) {
		if (test.test == Test::CALIBRATE) calibrator.start();
		else latency.start();
	}
	if (!testing) return;
	if (std::min(port.activeIn.load(), port.activeOut.load()) <= test.channel) {
		finishTest(); // the device went away
		return;
	}
	// A dropout says nothing about the voltage, but its time still counts.
	if (test.test == Test::CALIBRATE && received && calibrator.process(raw[test.channel], dt)) {
		test.fit = calibrator.result;
		test.calibration = calibrator.calibration;
		finishTest();
	}
	if (test.test == Test::LATENCY && latency.process(received ? raw[test.channel] : latency.before, dt)) {
		if (latency.result >= 0) test.latencySeconds = latency.result * dt;
		finishTest();
	}
}

void Cv8Module::send(const ProcessArgs& args, bool bypassed) {
	int active = port.activeOut;
	int rawTo = bypassed ? -1 : rawChannel.load();
	bool testRunning = !bypassed && testing;
	// The rest send digital silence, without the calibration's offset.
	auto inUse = [&](int i) { return inputs[TO_INPUT + i].isConnected() || (testRunning && i == test.channel); };
	Cv8Port::Frame frame = {};
	for (int i = 0; i < CHANNELS; i++) {
		float volts = bypassed ? 0.f : inputs[TO_INPUT + i].getVoltageSum();
		if (testRunning && i == test.channel)
			volts = test.test == Test::CALIBRATE ? calibrator.volts() : latency.volts();
		bool clipped = false;
		if (i == rawTo) {
			volts = rawVolts;
			frame.samples[i] = rawToSample(volts, clipped);
		}
		else if (inUse(i))
			frame.samples[i] = voltsToSample(volts, calibration[TO][i].load(), clipped);
		if (clipped && i < active) clipTime[i] = CLIP_SECONDS;
		lastTo[i] = i < active ? volts : 0.f;
	}
	if (active > 0 && !port.toDevice.full())
		port.toDevice.push(frame);

	if (lightDivider.process()) {
		float dt = args.sampleTime * lightDivider.getDivision();
		for (int i = 0; i < CHANNELS; i++) {
			setLights(TO_LIGHT + 2 * i, lastTo[i], dt);
			setLights(FROM_LIGHT + 2 * i, lastFrom[i], dt);
			lights[CLIP_LIGHT + i].setBrightness(clipTime[i] > 0.f);
			clipTime[i] = std::max(clipTime[i] - dt, 0.f);
			bool clipped;
			port.idle[i] = inUse(i) ? voltsToSample(0.f, calibration[TO][i].load(), clipped) : 0.f;
		}
	}
}

void Cv8Module::process(const ProcessArgs& args) {
	bool received = !port.fromDevice.empty();
	int active = received ? port.activeIn.load() : 0;
	float raw[CHANNELS] = {};
	if (received) {
		Cv8Port::Frame frame = port.fromDevice.shift();
		for (int i = 0; i < active; i++) raw[i] = sampleToRaw(frame.samples[i]);
	}
	for (int i = 0; i < CHANNELS; i++) {
		lastFrom[i] = i < active ? calibration[FROM][i].load().apply(raw[i]) : 0.f;
		outputs[FROM_OUTPUT + i].setVoltage(lastFrom[i]);
	}
	runTest(received, raw, args.sampleTime);
	send(args, false);
}

void Cv8Module::processBypass(const ProcessArgs& args) {
	if (!port.fromDevice.empty()) port.fromDevice.shift();
	for (int i = 0; i < CHANNELS; i++) {
		lastFrom[i] = 0.f;
		outputs[FROM_OUTPUT + i].setVoltage(0.f);
	}
	testRequested = false;
	if (testing) finishTest();
	send(args, true);
}

void Cv8Module::onSampleRateChange(const SampleRateChangeEvent& e) {
	port.toDevice.clear();
	port.fromDevice.clear();
}

////////////////////
// Calibration
////////////////////

void Cv8Module::setCalibration(Direction direction, int channel, Calibration c) {
	calibration[direction][channel] = c;
}

void Cv8Module::resetCalibration() {
	for (int i = 0; i < CHANNELS; i++) {
		setCalibration(TO, i, Calibration());
		setCalibration(FROM, i, Calibration());
	}
}

void Cv8Module::sendRaw(int channel, float volts) {
	rawVolts = volts;
	rawChannel = channel;
}

bool Cv8Module::startTest(Test kind, int channel) {
	if (testing || testDone || isBypassed()) return false;
	if (std::min(port.activeIn.load(), port.activeOut.load()) <= channel) return false;
	stopRaw();
	test = Result();
	test.test = kind;
	test.channel = channel;
	testing = true;
	testRequested = true;
	return true;
}

bool Cv8Module::takeResult(Result& result) {
	if (!testDone) return false;
	result = test;
	testDone = false;
	if (result.test == Test::CALIBRATE && result.fit == Fit::OK)
		setCalibration(FROM, result.channel, result.calibration);
	return true;
}

////////////////////
// Saving
////////////////////

static json_t* calibrationToJson(const Cv8Module& module, Cv8Module::Direction direction) {
	json_t* list = json_array();
	for (int i = 0; i < CHANNELS; i++) {
		Calibration c = module.getCalibration(direction, i);
		json_array_append_new(list, json_pack("{s:f, s:f}", "gain", c.gain, "offset", c.offset));
	}
	return list;
}

static void calibrationFromJson(Cv8Module& module, json_t* root) {
	for (Cv8Module::Direction direction : {Cv8Module::TO, Cv8Module::FROM}) {
		json_t* list = json_object_get(root, CALIBRATION_KEYS[direction]);
		for (int i = 0; i < CHANNELS && i < (int) json_array_size(list); i++) {
			json_t* item = json_array_get(list, i);
			json_t *gain = json_object_get(item, "gain"), *offset = json_object_get(item, "offset");
			if (!json_is_number(gain) || !json_is_number(offset)) continue;
			Calibration c(json_number_value(gain), json_number_value(offset));
			if (check(c) == Fit::OK) module.setCalibration(direction, i, c);
		}
	}
}

void Cv8Module::onReset(const ResetEvent& e) {
	Module::onReset(e);
	stopRaw();
	port.resetStarts();
	port.selectDriver(-1);
}

json_t* Cv8Module::dataToJson() {
	json_t* root = port.saveJson();
	for (Direction direction : {TO, FROM})
		json_object_set_new(root, CALIBRATION_KEYS[direction], calibrationToJson(*this, direction));
	return root;
}

void Cv8Module::dataFromJson(json_t* root) {
	calibrationFromJson(*this, root);
	port.loadJson(root);
}

std::string Cv8Module::defaultsPath() {
	// Not in the plugin's own folder, which Rack replaces with every update.
	return asset::user("Magpie/cv-8.json");
}

bool Cv8Module::saveDefaults() {
	std::string path = defaultsPath();
	system::createDirectories(system::getDirectory(path));
	json_t* root = json_object();
	for (Direction direction : {TO, FROM})
		json_object_set_new(root, CALIBRATION_KEYS[direction], calibrationToJson(*this, direction));
	bool saved = json_dump_file(root, path.c_str(), JSON_INDENT(2)) == 0;
	json_decref(root);
	return saved;
}

void Cv8Module::loadDefaults() {
	json_error_t error;
	json_t* root = json_load_file(defaultsPath().c_str(), 0, &error);
	if (!root) return;
	calibrationFromJson(*this, root);
	json_decref(root);
}
