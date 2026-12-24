// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// The voltage, calibration and channel arithmetic of CV 8, free of Rack so
// it can be tested alone.
//
// "Raw" volts are what the converter would give with no calibration: 10 raw
// volts are digital full scale, 1.0.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace cv8 {

constexpr int CHANNELS = 8;
constexpr float FULL_SCALE_VOLTS = 10.f;
/** Channel 13: clear of the speakers, and where the Fireface UCX II's ADAT begins. */
constexpr int DEFAULT_START = 12;

////////////////////
// Calibration
////////////////////

/** A straight-line correction: wanted jack volts to raw volts on the way out,
raw volts to jack volts on the way in. */
struct Calibration {
	float gain, offset;

	constexpr Calibration(float gain = 1.f, float offset = 0.f) : gain(gain), offset(offset) {}
	float apply(float volts) const { return volts * gain + offset; }
	bool isDefault() const { return gain == 1.f && offset == 0.f; }
};

enum class Fit {
	OK,
	NO_SIGNAL,   // both readings are about the same
	BACKWARDS,   // the second reading is lower than the first
	BAD_GAIN,
	BAD_OFFSET,
	UNSTEADY,    // the voltage doesn't hold, as through an AC-coupled input
	NOT_STRAIGHT // a third point is off the line through the first two
};

inline const char* describe(Fit fit) {
	switch (fit) {
		case Fit::OK: return "Calibrated";
		case Fit::NO_SIGNAL: return "No change, check the cable";
		case Fit::BACKWARDS: return "Readings are reversed";
		case Fit::BAD_GAIN: return "5 V reading is too far off";
		case Fit::BAD_OFFSET: return "0 V reading is too far off";
		case Fit::UNSTEADY: return "Not steady, check DC jumper";
		case Fit::NOT_STRAIGHT: return "Readings don't line up";
	}
	return "";
}

// The ES-10 gives up to 11 V and takes up to 12 V at full scale, so honest gains
// are near 0.91 out and 1.2 in. A line-level input (3.5 V) is far outside.
constexpr float MIN_GAIN = 0.7f, MAX_GAIN = 1.4f, MAX_OFFSET_VOLTS = 1.f;
constexpr float LOW_VOLTS = 0.f, HIGH_VOLTS = 5.f;

inline Fit check(const Calibration& c) {
	// Written so that NaN fails too.
	if (!(c.gain >= MIN_GAIN && c.gain <= MAX_GAIN)) return Fit::BAD_GAIN;
	if (!(std::fabs(c.offset) <= MAX_OFFSET_VOLTS)) return Fit::BAD_OFFSET;
	return Fit::OK;
}

/** The line that takes x0 to y0 and x1 to y1. Changes `out` only when it's OK. */
inline Fit fitLine(float x0, float y0, float x1, float y1, Calibration& out) {
	if (!std::isfinite(x0) || !std::isfinite(x1) || !std::isfinite(y0) || !std::isfinite(y1))
		return Fit::BAD_GAIN;
	if (std::fabs(x1 - x0) < 0.1f) return Fit::NO_SIGNAL;
	if (x1 < x0) return Fit::BACKWARDS;
	Calibration c;
	c.gain = (y1 - y0) / (x1 - x0);
	c.offset = y0 - c.gain * x0;
	Fit fit = check(c);
	if (fit == Fit::OK) out = c;
	return fit;
}

/** From what a meter reads at the jack while raw 0 V and raw 5 V are sent. */
inline Fit fitOutput(float meterAtLow, float meterAtHigh, Calibration& out) {
	return fitLine(meterAtLow, LOW_VOLTS, meterAtHigh, HIGH_VOLTS, out);
}

/** From the raw volts received while the jack is at a true 0 V and 5 V. */
inline Fit fitInput(float rawAtLow, float rawAtHigh, Calibration& out) {
	return fitLine(rawAtLow, LOW_VOLTS, rawAtHigh, HIGH_VOLTS, out);
}

/** Reads a voltage a person typed: "5.483", "5,483 V" or "-12 mV". */
inline bool parseVolts(std::string text, float& volts) {
	std::replace(text.begin(), text.end(), ',', '.');
	char* end;
	float value = std::strtof(text.c_str(), &end);
	if (end == text.c_str() || !std::isfinite(value)) return false;
	std::string unit;
	for (; *end; end++)
		if (*end != ' ') unit += *end;
	if (unit == "mV" || unit == "mv") value /= 1000;
	else if (!unit.empty() && unit != "V" && unit != "v") return false;
	volts = value;
	return true;
}

////////////////////
// Scaling
////////////////////

/** Raw volts to a sample, held within full scale. `clipped` says if it had to be;
a clean 10 V is exactly full scale and doesn't count. */
inline float rawToSample(float raw, bool& clipped) {
	float sample = raw / FULL_SCALE_VOLTS;
	if (!std::isfinite(sample)) sample = 0.f;
	clipped = std::fabs(sample) > 1.f;
	return std::min(std::max(sample, -1.f), 1.f);
}

inline float sampleToRaw(float sample) { return sample * FULL_SCALE_VOLTS; }

inline float voltsToSample(float volts, const Calibration& c, bool& clipped) {
	return rawToSample(c.apply(std::isfinite(volts) ? volts : 0.f), clipped);
}

inline float sampleToVolts(float sample, const Calibration& c) { return c.apply(sampleToRaw(sample)); }

////////////////////
// Channel ranges
////////////////////

/** How many of our channels a device has from `start`, which counts from 0. */
inline int activeChannels(int deviceChannels, int start) {
	if (start < 0) return 0;
	return std::min(std::max(deviceChannels - start, 0), CHANNELS);
}

/** Channels as people count them: "13–20", "20", or "none". */
inline std::string rangeText(int start, int count) {
	if (count <= 0) return "none";
	std::string first = std::to_string(start + 1);
	return count == 1 ? first : first + "–" + std::to_string(start + count);
}

inline bool overlaps(int startA, int countA, int startB, int countB) {
	return countA > 0 && countB > 0 && startA < startB + countB && startB < startA + countA;
}

////////////////////
// Loopback tests, with TO n patched to FROM n
////////////////////

/** Calibrates an input: sends true 0, 5 and -5 V, and listens. The third checks
the line that the first two gave. */
struct InputCalibrator {
	static constexpr int POINTS = 3;
	static constexpr float SETTLE_SECONDS = 0.5f, HALF_SECONDS = 0.1f;
	static constexpr float STEADY_VOLTS = 0.02f, STRAIGHT_VOLTS = 0.03f;

	bool running = false;
	int point = 0;
	float time = 0.f;
	double sums[2] = {};
	int counts[2] = {};
	float raw[POINTS] = {};
	Fit result = Fit::NO_SIGNAL;
	Calibration calibration;

	static float target(int point) { return point == 0 ? LOW_VOLTS : point == 1 ? HIGH_VOLTS : -HIGH_VOLTS; }

	void start() {
		*this = InputCalibrator();
		running = true;
	}
	/** The true volts to send now. */
	float volts() const { return running ? target(point) : 0.f; }

	/** Takes the raw volts received. Returns true once, when it has finished. */
	bool process(float rawVolts, float dt) {
		if (!running) return false;
		time += dt;
		if (time < SETTLE_SECONDS) return false;
		if (time < SETTLE_SECONDS + 2 * HALF_SECONDS) {
			int half = time >= SETTLE_SECONDS + HALF_SECONDS;
			sums[half] += rawVolts;
			counts[half]++;
			return false;
		}
		float early = counts[0] ? sums[0] / counts[0] : 0.f, late = counts[1] ? sums[1] / counts[1] : 0.f;
		raw[point] = (early + late) / 2;
		if (std::fabs(early - late) > STEADY_VOLTS) return finish(Fit::UNSTEADY);
		sums[0] = sums[1] = 0;
		counts[0] = counts[1] = 0;
		time = 0.f;
		if (++point < POINTS) return false;
		Calibration c;
		Fit fit = fitInput(raw[0], raw[1], c);
		if (fit == Fit::OK && std::fabs(c.apply(raw[2]) - target(2)) > STRAIGHT_VOLTS) fit = Fit::NOT_STRAIGHT;
		calibration = c;
		return finish(fit);
	}

private:
	bool finish(Fit fit) {
		running = false;
		result = fit;
		return true;
	}
};

/** Times a 5 V step from a TO jack back to its FROM jack. */
struct LatencyTest {
	static constexpr float QUIET_SECONDS = 0.5f, TIMEOUT_SECONDS = 1.f, RISE_VOLTS = 2.f;

	bool running = false, sending = false;
	float time = 0.f, before = 0.f;
	int frames = 0;
	/** The delay in engine samples, or -1 if the step never came back. */
	int result = -1;

	void start() {
		*this = LatencyTest();
		running = true;
	}
	float volts() const { return running && sending ? HIGH_VOLTS : 0.f; }

	/** Takes the raw volts received. Returns true once, when it has finished. */
	bool process(float rawVolts, float dt) {
		if (!running) return false;
		time += dt;
		if (!sending) {
			before = rawVolts;
			if (time >= QUIET_SECONDS) {
				sending = true;
				time = 0.f;
			}
			return false;
		}
		// The first call after the step went out is one sample later.
		frames++;
		if (rawVolts - before > RISE_VOLTS) result = frames;
		else if (time < TIMEOUT_SECONDS) return false;
		running = false;
		return true;
	}
};

} // namespace cv8
