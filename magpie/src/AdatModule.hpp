// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <rack.hpp>
#include "AdatCore.hpp"
#include "AdatPort.hpp"

/** The engine side of ADAT CV 8. "To" is Rack to hardware, "from" is back. */
struct AdatModule : rack::engine::Module {
	// Patches save cables by these numbers.
	enum ParamId { PARAMS_LEN };
	enum InputId { TO_INPUT, INPUTS_LEN = TO_INPUT + adat::CHANNELS };
	enum OutputId { FROM_OUTPUT, OUTPUTS_LEN = FROM_OUTPUT + adat::CHANNELS };
	enum LightId {
		TO_LIGHT, // positive, then negative, for each channel
		FROM_LIGHT = TO_LIGHT + 2 * adat::CHANNELS,
		CLIP_LIGHT = FROM_LIGHT + 2 * adat::CHANNELS,
		LIGHTS_LEN = CLIP_LIGHT + adat::CHANNELS
	};
	enum Direction { TO, FROM };

	AdatPort port;

	AdatModule();
	~AdatModule();
	void process(const ProcessArgs& args) override;
	void processBypass(const ProcessArgs& args) override;
	void onSampleRateChange(const SampleRateChangeEvent& e) override;
	/** Closes the device. Calibration stays, because it belongs to the hardware. */
	void onReset(const ResetEvent& e) override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* root) override;

	adat::Calibration getCalibration(Direction direction, int channel) const { return calibration[direction][channel]; }
	void setCalibration(Direction direction, int channel, adat::Calibration c);
	void resetCalibration();
	/** Saves this calibration for new modules, or loads it. */
	static std::string defaultsPath();
	bool saveDefaults();
	void loadDefaults();

	/** Sends uncalibrated volts on one channel instead of its input. */
	void sendRaw(int channel, float volts);
	void stopRaw() { rawChannel = -1; }
	/** The channel that gets raw volts, or -1. */
	int rawSending() const { return rawChannel; }
	bool isSendingRaw(int channel, float volts) const { return rawChannel == channel && rawVolts == volts; }

	// Tests that need TO n patched to FROM n. They start here, run in process(),
	// and are picked up with takeResult().
	enum class Test { NONE, CALIBRATE, LATENCY };
	struct Result {
		Test test = Test::NONE;
		int channel = 0;
		adat::Fit fit = adat::Fit::NO_SIGNAL;
		adat::Calibration calibration;
		float latencySeconds = -1.f;
	};
	/** Returns false if the channels aren't in use or a test is running. */
	bool startTest(Test test, int channel);
	bool isTesting() const { return testing; }
	/** Returns true once for each finished test. Stores a good calibration. */
	bool takeResult(Result& result);

private:
	/** Finishes a test. Returns nothing to send when none is running. */
	void runTest(bool received, const float* raw, float dt);
	void finishTest();
	void send(const ProcessArgs& args, bool bypassed);
	void setLights(int first, float volts, float dt);

	std::atomic<adat::Calibration> calibration[2][adat::CHANNELS];
	std::atomic<int> rawChannel{-1};
	std::atomic<float> rawVolts{0.f};

	std::atomic<bool> testing{false}, testRequested{false}, testDone{false};
	Result test;
	adat::InputCalibrator calibrator;
	adat::LatencyTest latency;

	rack::dsp::ClockDivider lightDivider;
	float clipTime[adat::CHANNELS] = {};
	float lastTo[adat::CHANNELS] = {}, lastFrom[adat::CHANNELS] = {};
};
