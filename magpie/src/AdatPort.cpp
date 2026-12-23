// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "AdatPort.hpp"

using namespace rack;
using adat::CHANNELS;

static const AdatPort::Start HARDWARE_START(adat::DEFAULT_START, adat::DEFAULT_START), DAW_START(0, 0);

/** The driver Rack will really use for this ID, which may not exist here. */
static bool isDawDriver(int driverId) {
	audio::Driver* driver = audio::getDriver(driverId);
	if (!driver) {
		std::vector<int> ids = audio::getDriverIds();
		driver = ids.empty() ? nullptr : audio::getDriver(ids[0]);
	}
	return driver && driver->getName() == "DAW";
}

/** The most engine samples to keep waiting for a device block of this size. */
static size_t mostWaiting(int frames, float engineRate, float deviceRate) {
	return std::max((int) std::ceil(2.0 * frames * engineRate / deviceRate) - 1, 1);
}

AdatPort::AdatPort(engine::Module* module)
	: module(module), hardwareStart(HARDWARE_START), dawStart(DAW_START) {
	maxInputs = maxOutputs = CHANNELS;
	for (auto& sample : idle) sample = 0.f;
	toConverter.setQuality(6);
	fromConverter.setQuality(6);
}

////////////////////
// Settings, on the UI thread
////////////////////

void AdatPort::setMaster(bool master) {
	if (master)
		APP->engine->setMasterModule(module);
	else if (isMaster())
		APP->engine->setMasterModule(NULL);
}

bool AdatPort::isMaster() {
	return APP->engine->getMasterModule() == module;
}

bool AdatPort::isDaw() {
	return isDawDriver(getDriverId());
}

void AdatPort::selectDriver(int driverId) {
	// Close the device first, so that the channels can't change under it.
	setDeviceId(-1);
	Start start = isDawDriver(driverId) ? dawStart : hardwareStart;
	outputOffset = start.out;
	inputOffset = start.in;
	setDriverId(driverId);
}

void AdatPort::setStart(Start start) {
	start.out = std::max(start.out, 0);
	start.in = std::max(start.in, 0);
	(isDaw() ? dawStart : hardwareStart) = start;
	auto apply = [&]() {
		outputOffset = start.out;
		inputOffset = start.in;
	};
	if (device) {
		// Rack adds these to its buffer pointers several times per block. A change
		// in between could send us past the end of the buffer.
		std::lock_guard<std::mutex> lock(device->processMutex);
		apply();
	}
	else
		apply();
}

void AdatPort::resetStarts() {
	setDeviceId(-1);
	hardwareStart = HARDWARE_START;
	dawStart = DAW_START;
}

bool AdatPort::hasOverlap() {
	if (!device) return false;
	// Only the UI thread changes this set, so reading it here needs no lock.
	for (audio::Port* other : device->subscribed)
		if (other != this && adat::overlaps(outputOffset, getNumOutputs(), other->outputOffset, other->getNumOutputs()))
			return true;
	return false;
}

json_t* AdatPort::saveJson() {
	json_t* root = json_object();
	json_object_set_new(root, "audio", toJson());
	auto save = [&](const char* key, Start start) {
		json_object_set_new(root, key, json_pack("{s:i, s:i}", "out", start.out, "in", start.in));
	};
	save("hardwareStart", hardwareStart);
	save("dawStart", dawStart);
	return root;
}

void AdatPort::loadJson(json_t* root) {
	resetStarts();
	auto load = [&](const char* key, Start& start) {
		json_t* start_ = json_object_get(root, key);
		json_t *out = json_object_get(start_, "out"), *in = json_object_get(start_, "in");
		if (json_is_integer(out)) start.out = clamp((int) json_integer_value(out), 0, 4096);
		if (json_is_integer(in)) start.in = clamp((int) json_integer_value(in), 0, 4096);
	};
	load("hardwareStart", hardwareStart);
	load("dawStart", dawStart);

	json_t* audio = json_object_get(root, "audio");
	if (!json_is_object(audio)) {
		selectDriver(-1);
		return;
	}
	json_t* driver = json_object_get(audio, "driver");
	Start start = isDawDriver(json_is_integer(driver) ? json_integer_value(driver) : -1) ? dawStart : hardwareStart;
	// Rack's fromJson() opens the device before it reads the first channels, so
	// they are set here, and made the same in what it reads.
	outputOffset = start.out;
	inputOffset = start.in;
	json_t* copy = json_deep_copy(audio);
	json_object_set_new(copy, "outputOffset", json_integer(start.out));
	json_object_set_new(copy, "inputOffset", json_integer(start.in));
	fromJson(copy);
	json_decref(copy);
}

////////////////////
// The device thread
////////////////////

void AdatPort::processInput(const float* input, int stride, int frames) {
	int in = getNumInputs(), out = getNumOutputs();
	deviceRate = getSampleRate();
	framesWanted = 0;
	if (deviceRate <= 0.f) return;
	activeIn = in;
	activeOut = out;

	if (!APP->engine->getMasterModule()) setMaster(true);
	bool master = isMaster();
	// With Rack's sample rate on Auto, this makes the engine follow the device.
	if (master) APP->engine->setSuggestedSampleRate(deviceRate);
	float engineRate = APP->engine->getSampleRate();

	if (in > 0) {
		// Old samples only add delay. The master has none it still needs.
		if (master || fromDevice.size() > mostWaiting(frames, engineRate, deviceRate))
			fromDevice.clear();
		// This only copies the samples when the rates are the same.
		fromConverter.setRates(deviceRate, engineRate);
		fromConverter.setChannels(in);
		int used = frames, made = fromDevice.capacity();
		fromConverter.process(input, stride, &used, (float*) fromDevice.endData(), CHANNELS, &made);
		fromDevice.endIncr(made);
		framesWanted = fromDevice.size();
	}
	else {
		fromDevice.clear();
		framesWanted = std::max((int) std::ceil(frames * engineRate / deviceRate) - (int) toDevice.size(), 0);
	}
}

void AdatPort::processBuffer(const float* input, int inputStride, float* output, int outputStride, int frames) {
	if (framesWanted > 0 && isMaster())
		APP->engine->stepBlock(framesWanted);
}

void AdatPort::processOutput(float* output, int stride, int frames) {
	int out = activeOut;
	if (deviceRate <= 0.f) return;
	float engineRate = APP->engine->getSampleRate();
	int made = 0;
	if (out > 0) {
		toConverter.setRates(engineRate, deviceRate);
		toConverter.setChannels(out);
		int used = toDevice.size();
		made = frames;
		toConverter.process((const float*) toDevice.startData(), CHANNELS, &used, output, stride, &made);
		toDevice.startIncr(used);
	}
	for (int i = 0; i < frames; i++)
		for (int c = 0; c < out; c++) {
			float& sample = output[i * stride + c];
			// Resampling can overshoot, so full scale is held here too.
			sample = i < made ? math::clamp(sample, -1.f, 1.f) : idle[c].load();
		}
	if (toDevice.size() > mostWaiting(frames, engineRate, deviceRate))
		toDevice.clear();
}

void AdatPort::onStartStream() {
	toDevice.clear();
	fromDevice.clear();
}

void AdatPort::onStopStream() {
	activeOut = activeIn = 0;
	deviceRate = 0.f;
	toDevice.clear();
	fromDevice.clear();
	// The engine may be locked by whoever closes the device, as when a module is
	// reset, so this must not lock it again.
	if (isMaster())
		APP->engine->setMasterModule_NoLock(NULL);
}
