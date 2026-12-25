// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <rack.hpp>
#include "Cv8Core.hpp"

/** Eight channels each way on an audio device, from any first channel.

It works with the engine the way Rack's own Audio modules do. The device thread
calls processInput(), processBuffer() and processOutput() on every module that
uses the device. One of them is the engine's master and runs the engine for as
many samples as came in, so everything on one device shares one clock. */
struct Cv8Port : rack::audio::Port {
	/** First channels, counted from 0. */
	struct Start {
		int out, in;
		Start(int out, int in) : out(out), in(in) {}
	};
	typedef rack::dsp::Frame<cv8::CHANNELS> Frame;
	typedef rack::dsp::DoubleRingBuffer<Frame, 32768> Buffer;

	/** Samples at the engine's rate. */
	Buffer toDevice, fromDevice;
	/** How many channels the device has for us now. 0 without a device. */
	std::atomic<int> activeOut{0}, activeIn{0};
	/** What to send when the engine has nothing: 0 V at each jack in use. */
	std::atomic<float> idle[cv8::CHANNELS];

	Cv8Port(rack::engine::Module* module);

	void setMaster(bool master);
	bool isMaster();

	/** Use these instead of setDriverId(), so that the driver opens on its own
	first channels. A DAW does its own routing, so it starts at 1. */
	void selectDriver(int driverId);
	bool isDaw();
	Start getStart() { return isDaw() ? dawStart : hardwareStart; }
	void setStart(Start start);
	void resetStarts();
	/** Whether another module sends to any of our channels. */
	bool hasOverlap();

	json_t* saveJson();
	void loadJson(json_t* root);

	void processInput(const float* input, int stride, int frames) override;
	void processBuffer(const float* input, int inputStride, float* output, int outputStride, int frames) override;
	void processOutput(float* output, int stride, int frames) override;
	void onStartStream() override;
	void onStopStream() override;

private:
	rack::engine::Module* module;
	rack::dsp::SampleRateConverter<cv8::CHANNELS> toConverter, fromConverter;
	Start hardwareStart, dawStart;
	float deviceRate = 0.f;
	int framesWanted = 0;
};
