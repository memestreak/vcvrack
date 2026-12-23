// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include "AdatCore.hpp"
#include "check.hpp"

using namespace adat;

static bool near(float a, float b, float by = 0.0005f) { return std::fabs(a - b) <= by; }

int main() {
	const float NOT_A_NUMBER = std::numeric_limits<float>::quiet_NaN(), HUGE_VOLTS = std::numeric_limits<float>::infinity();
	bool clipped;

	// 10 V is full scale, and exactly 10 V isn't clipping.
	for (float v : {0.f, 5.f, -5.f, 10.f, -10.f, 0.001f}) {
		CHECK(voltsToSample(v, {}, clipped) == v / 10.f && !clipped);
		CHECK(near(sampleToVolts(v / 10.f, {}), v, 1e-6f));
	}
	CHECK(voltsToSample(10.01f, {}, clipped) == 1.f && clipped);
	CHECK(voltsToSample(-12, {}, clipped) == -1.f && clipped);
	// The clamp comes after calibration, so what counts is the corrected value.
	CHECK(near(voltsToSample(10.5f, {0.9f, 0}, clipped), 0.945f) && !clipped);
	CHECK(voltsToSample(9.5f, {1.1f, 0}, clipped) == 1.f && clipped);
	CHECK(voltsToSample(NOT_A_NUMBER, {0.9f, 0.1f}, clipped) == 0.01f && !clipped);
	CHECK(voltsToSample(HUGE_VOLTS, {}, clipped) == 0.f);

	// An output that gives 1.1 times the raw volts, 30 mV low. After calibration
	// every requested voltage is what the jack gives.
	auto outputJack = [](float sample) { return sample * 10.f * 1.1f - 0.03f; };
	Calibration out;
	CHECK(fitOutput(outputJack(0), outputJack(0.5f), out) == Fit::OK);
	CHECK(near(out.gain, 1 / 1.1f) && near(out.offset, 0.03f / 1.1f));
	for (float v = -10; v <= 10; v += 0.25f) CHECK(near(outputJack(voltsToSample(v, out, clipped)), v) && !clipped);
	// An input that reads 12 V as full scale, with a DC offset.
	auto inputSample = [](float volts) { return volts / 12.f + 0.004f; };
	Calibration in;
	CHECK(fitInput(sampleToRaw(inputSample(0)), sampleToRaw(inputSample(5)), in) == Fit::OK);
	for (float v = -11; v <= 11; v += 0.25f) CHECK(near(sampleToVolts(inputSample(v), in), v));

	// Wrong readings are refused and leave the calibration alone.
	Calibration kept{0.9f, 0.1f};
	auto refused = [&](float low, float high, Fit why) {
		CHECK(fitOutput(low, high, kept) == why);
		CHECK(kept.gain == 0.9f && kept.offset == 0.1f);
		CHECK(describe(why)[0]);
	};
	refused(0, 0, Fit::NO_SIGNAL);
	refused(0, 0.05f, Fit::NO_SIGNAL);
	refused(0, -5, Fit::BACKWARDS);
	refused(5, 0, Fit::BACKWARDS);
	refused(0, 50, Fit::BAD_GAIN);
	refused(0, 1.7f, Fit::BAD_GAIN);
	refused(0, 5000, Fit::BAD_GAIN); // typed in millivolts
	refused(2, 7, Fit::BAD_OFFSET);
	refused(NOT_A_NUMBER, 5, Fit::BAD_GAIN);
	refused(0, HUGE_VOLTS, Fit::BAD_GAIN);
	CHECK(check({NOT_A_NUMBER, 0}) != Fit::OK && check({1, NOT_A_NUMBER}) != Fit::OK && check({}) == Fit::OK);

	// Readings as people type them.
	float typed = 0;
	for (const char* s : {"5.483", " 5,483", "5.483 V", "5.483v", "5483 mV", "+5.483"}) CHECK(parseVolts(s, typed) && near(typed, 5.483f));
	CHECK(parseVolts("-12mV", typed) && near(typed, -0.012f));
	for (const char* s : {"", "V", "abc", "5.4.3", "5 A", "inf", "nan", "5 5"}) CHECK(!parseVolts(s, typed));
	CHECK(near(typed, -0.012f));

	// Channel ranges, counted from 0 inside and from 1 on screen.
	CHECK(activeChannels(20, DEFAULT_START) == 8 && rangeText(DEFAULT_START, 8) == "13–20");
	CHECK(activeChannels(16, 12) == 4 && rangeText(12, 4) == "13–16");
	CHECK(activeChannels(20, 19) == 1 && rangeText(19, 1) == "20");
	CHECK(activeChannels(12, 12) == 0 && activeChannels(2, 12) == 0 && activeChannels(0, 0) == 0);
	CHECK(activeChannels(20, -1) == 0 && activeChannels(64, 0) == 8);
	CHECK(rangeText(12, 0) == "none");
	CHECK(overlaps(12, 8, 8, 8) && overlaps(8, 8, 12, 8) && overlaps(12, 8, 16, 4) && overlaps(0, 16, 12, 8));
	CHECK(!overlaps(12, 8, 0, 8) && !overlaps(12, 8, 4, 8) && !overlaps(12, 0, 12, 8));

	// Automatic input calibration through a cable with a delay.
	const float DT = 1.f / 48000;
	auto calibrate = [&](std::function<float(float)> cable, int delay = 700) {
		InputCalibrator c;
		c.start();
		std::deque<float> line(delay, 0.f);
		for (int i = 0; i < 48000 * 4; i++) {
			line.push_back(c.volts());
			bool done = c.process(sampleToRaw(cable(line.front())), DT);
			line.pop_front();
			if (done) {
				CHECK(!c.running && c.volts() == 0.f && !c.process(0, DT));
				return c;
			}
		}
		CHECK(false);
		return c;
	};
	InputCalibrator c = calibrate(inputSample);
	CHECK(c.result == Fit::OK && near(c.calibration.gain, in.gain) && near(c.calibration.offset, in.offset));
	CHECK(calibrate(inputSample, 16000).result == Fit::OK); // the slowest block size
	CHECK(calibrate([](float) { return 0.003f; }).result == Fit::NO_SIGNAL);
	CHECK(calibrate([](float v) { return -v / 12; }).result == Fit::BACKWARDS);
	CHECK(calibrate([](float v) { return std::min(v / 3.5f, 1.f); }).result == Fit::BAD_GAIN); // line level
	CHECK(calibrate([](float v) { return std::max(v, 0.f) / 12; }).result == Fit::NOT_STRAIGHT);
	// An AC-coupled input lets a step through and then drifts back to zero.
	float low = 0;
	CHECK(calibrate([&](float v) { low += (v - low) * DT / 0.5f; return (v - low) / 12; }).result == Fit::UNSTEADY);

	// Latency comes back as the exact number of samples.
	for (int delay : {1, 64, 256, 9000}) {
		LatencyTest t;
		t.start();
		std::deque<float> line(delay, 0.f);
		bool done = false;
		for (int i = 0; i < 48000 * 2 && !done; i++) {
			// As in the module: hear a sample, then send one.
			done = t.process(sampleToRaw(inputSample(line.front())), DT);
			line.pop_front();
			line.push_back(t.volts());
		}
		CHECK(done && t.result == delay);
	}
	LatencyTest unplugged;
	unplugged.start();
	bool done = false;
	for (int i = 0; i < 48000 * 2 && !done; i++) done = unplugged.process(0, DT);
	CHECK(done && unplugged.result == -1);

	printf("adat core: %d checks passed\n", checks);
}
