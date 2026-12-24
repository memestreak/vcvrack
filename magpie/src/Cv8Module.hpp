// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <rack.hpp>
#include "Cv8Core.hpp"
#include "Cv8Port.hpp"

/** The engine side of CV 8. "To" is Rack to hardware, "from" is back. */
struct Cv8Module : rack::engine::Module {
	// Patches save cables by these numbers.
	enum ParamId { PARAMS_LEN };
	enum InputId { TO_INPUT, INPUTS_LEN = TO_INPUT + cv8::CHANNELS };
	enum OutputId { FROM_OUTPUT, OUTPUTS_LEN = FROM_OUTPUT + cv8::CHANNELS };
	enum LightId {
		TO_LIGHT, // positive, then negative, for each channel
		FROM_LIGHT = TO_LIGHT + 2 * cv8::CHANNELS,
		CLIP_LIGHT = FROM_LIGHT + 2 * cv8::CHANNELS,
		LIGHTS_LEN = CLIP_LIGHT + cv8::CHANNELS
	};
	enum Direction { TO, FROM };

	Cv8Port port;

	Cv8Module();
	~Cv8Module();
	void process(const ProcessArgs& args) override;
	void processBypass(const ProcessArgs& args) override;
	void onSampleRateChange(const SampleRateChangeEvent& e) override;
	/** Closes the device. Calibration stays, because it belongs to the hardware. */
	void onReset(const ResetEvent& e) override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* root) override;

	cv8::Calibration getCalibration(Direction direction, int channel) const { return calibration[direction][channel]; }
	void setCalibration(Direction direction, int channel, cv8::Calibration c);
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
		cv8::Fit fit = cv8::Fit::NO_SIGNAL;
		cv8::Calibration calibration;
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

	std::atomic<cv8::Calibration> calibration[2][cv8::CHANNELS];
	std::atomic<int> rawChannel{-1};
	std::atomic<float> rawVolts{0.f};

	std::atomic<bool> testing{false}, testRequested{false}, testDone{false};
	Result test;
	cv8::InputCalibrator calibrator;
	cv8::LatencyTest latency;

	rack::dsp::ClockDivider lightDivider;
	float clipTime[cv8::CHANNELS] = {};
	float lastTo[cv8::CHANNELS] = {}, lastFrom[cv8::CHANNELS] = {};
};
