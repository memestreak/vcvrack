// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// The voltages and trigger timing of Drum CV, free of Rack so they can be
// tested alone.
//
// Every CV has a knob, for its voltage at the softest hit, and two amounts: how
// far it moves from the softest to the hardest hit, and how much it varies by
// chance from one hit to the next.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace drumcv {

constexpr int COLUMNS = 10;
constexpr float LIMIT_VOLTS = 10.f, SMALLEST_RANGE = 0.1f;
/** The trigger's height goes from 0 V to HIGHEST_TRIGGER. Some drums play harder for a higher one. */
constexpr float DEFAULT_TRIGGER = 5.f, HIGHEST_TRIGGER = 10.f;
/** The most characters in a column's label. */
constexpr int LABEL_LENGTH = 8;

/** One number for each CV. */
typedef std::array<float, COLUMNS> Numbers;

////////////////////
// Columns
////////////////////

struct Range {
	float low, high;

	constexpr Range(float low = 0.f, float high = 5.f) : low(low), high(high) {}
	float clamp(float volts) const { return std::min(std::max(volts, low), high); }
	float size() const { return high - low; }
	/** Where a voltage is in the range, from 0 to 1. */
	float position(float volts) const { return (clamp(volts) - low) / size(); }
	/** Whether a column can have it. Written so that NaN can't. */
	bool isValid() const { return low >= -LIMIT_VOLTS && high <= LIMIT_VOLTS && size() >= SMALLEST_RANGE * 0.999f; }
	bool operator==(const Range& other) const { return low == other.low && high == other.high; }

	/** The most that the two amounts can be. */
	float mostVelocity() const { return size(); }
	float mostVariation() const { return size() / 2; }
};

constexpr Range TRIGGER_RANGE(0.f, HIGHEST_TRIGGER);

/** One CV: its name, its range, and whether the drum has it at all. */
struct Column {
	std::string label;
	Range range;
	bool used = true;

	/** What the jack may send. An unused one stays at 0 V. */
	Range limits() const { return used ? range : Range(0.f, 0.f); }
};

typedef std::array<Column, COLUMNS> Columns;
typedef std::array<std::string, COLUMNS> Labels;

inline Labels labelsOf(const Columns& columns) {
	Labels labels;
	for (int c = 0; c < COLUMNS; c++) labels[c] = columns[c].label;
	return labels;
}

inline void setLabels(Columns& columns, const Labels& labels) {
	for (int c = 0; c < COLUMNS; c++) columns[c].label = labels[c];
}

inline Columns defaultColumns() {
	Columns columns;
	for (int c = 0; c < COLUMNS; c++) columns[c].label = "CV " + std::to_string(c + 1);
	return columns;
}

////////////////////
// Sounds
////////////////////

/** All the knobs and rings. */
struct Settings {
	Numbers volts = {};
	/** What is added for the hardest hit, with a sign. In between it's in proportion. */
	Numbers velocity = {};
	/** Each hit is off by a random part of this, up or down. */
	Numbers variation = {};
	float trigger = DEFAULT_TRIGGER, triggerVelocity = 0.f;

	bool operator==(const Settings& other) const {
		return volts == other.volts && velocity == other.velocity && variation == other.variation
			&& trigger == other.trigger && triggerVelocity == other.triggerVelocity;
	}
};

inline void clampSettings(Settings& s, const Columns& columns) {
	auto within = [](float value, float most) { return std::min(std::max(value, -most), most); };
	for (int c = 0; c < COLUMNS; c++) {
		const Range& range = columns[c].range;
		s.volts[c] = range.clamp(s.volts[c]);
		s.velocity[c] = within(s.velocity[c], range.mostVelocity());
		s.variation[c] = std::max(within(s.variation[c], range.mostVariation()), 0.f);
	}
	s.trigger = TRIGGER_RANGE.clamp(s.trigger);
	s.triggerVelocity = within(s.triggerVelocity, TRIGGER_RANGE.mostVelocity());
}

/** Everything that a preset or an edit can change. */
struct Program {
	/** The chosen presets, or empty. */
	std::string module, sound;
	/** What to set by hand on the drum module. */
	std::string note;
	Columns columns = defaultColumns();
	/** Whether the labels are this patch's own, rather than the drum module's. */
	bool ownLabels = false;
	Settings settings;
	/** How much of each CV input counts, from -1 to 1. A sound doesn't include these,
	because they belong to what is patched. */
	Numbers cvAmounts = {};
};

////////////////////
// Hits
////////////////////

/** What the jacks send for one hit. */
struct Hit {
	Numbers volts = {};
	/** What velocity and variation added to each knob, before the limits. */
	Numbers shifts = {};
	float trigger = 0.f;

	/** Whether they send the same. */
	bool operator==(const Hit& other) const { return volts == other.volts && trigger == other.trigger; }
};

/** `hardness` is 1 for the hardest hit and 0 for the softest, which is the knobs
alone. `offsets` are random, from -1 to 1, or all 0 for no variation. */
inline Hit makeHit(const Settings& s, const std::array<Range, COLUMNS>& limits, float hardness, const Numbers& offsets) {
	Hit hit;
	for (int c = 0; c < COLUMNS; c++) {
		hit.shifts[c] = s.velocity[c] * hardness + s.variation[c] * offsets[c];
		hit.volts[c] = limits[c].clamp(s.volts[c] + hit.shifts[c]);
	}
	hit.trigger = TRIGGER_RANGE.clamp(s.trigger + s.triggerVelocity * hardness);
	return hit;
}

/** The voltages that come in at the CV inputs, and which of them have a cable. */
struct CvInputs {
	std::array<bool, COLUMNS> patched = {};
	Numbers volts = {};
};

/** With a cable in its CV input, a column has the CV instead of its velocity and
variation: the knob, plus the input times its amount. */
inline Settings withInputs(Settings s, const CvInputs& inputs, const Numbers& cvAmounts) {
	for (int c = 0; c < COLUMNS; c++) {
		if (!inputs.patched[c]) continue;
		s.volts[c] += inputs.volts[c] * cvAmounts[c];
		s.velocity[c] = s.variation[c] = 0.f;
	}
	return s;
}

/** The buttons 1 to 8, from the softest to the hardest, as MIDI velocity goes up. */
constexpr int STRENGTHS = 8;
inline float hardnessOf(int strength) { return strength / float(STRENGTHS - 1); }
inline float hardnessFromVelocity(float volts) { return std::min(std::max(volts / 10.f, 0.f), 1.f); }

/** Random numbers from -1 to 1, the same ones for the same seed. */
struct Random {
	uint32_t state = 0;

	float next() {
		state = state * 1664525u + 1013904223u;
		return int32_t(state) / 2147483648.f;
	}
	Numbers nextOffsets() {
		Numbers offsets;
		for (float& offset : offsets) offset = next();
		return offsets;
	}
};

////////////////////
// Playing
////////////////////

/** Finds rising edges. A signal that starts out high isn't one. */
struct Edge {
	static constexpr float RISE_VOLTS = 1.f, FALL_VOLTS = 0.1f;
	bool high = true;

	bool process(float volts) {
		if (high) {
			if (volts <= FALL_VOLTS) high = false;
			return false;
		}
		high = volts >= RISE_VOLTS;
		return high;
	}
};

/** Plays a hit: first the voltages, then, once the drum module has had time to
take them in, the trigger. From the hit to the end of its trigger the
voltages are steady. After that they follow the knobs, see follow().

A hit always gets the full wait before its trigger, so a hit that arrives:
- during the trigger pulse ends it and starts over. The wait is the gap that lets
  the drum see a new trigger.
- during the wait, and differs, replaces the hit that was waiting.
- during the wait, and is the same but for its random variation or its CV inputs,
  is taken as the same hit. The wait goes on, so even very fast repeats can't
  hold the trigger back forever. */
struct Player {
	static constexpr float PULSE_SECONDS = 0.010f;
	/** A CV can arrive slightly after its trigger, because every cable takes a sample.
	So early in the wait it still counts. */
	static constexpr float LATE_SECONDS = 0.001f;

	Hit held;

	/** `plain` is the hit without its variation and CV inputs. */
	void hit(const Hit& plain, const Hit& varied) {
		if (state == WAITING && plain == waiting) return;
		waiting = plain;
		held = varied;
		state = WAITING;
		time = 0.f;
	}
	/** Takes a CV input's voltage as it is now, if the hit has only just come. The wait goes on. */
	void takeLate(int column, float volts) {
		if (state == WAITING && time < LATE_SECONDS) held.volts[column] = volts;
	}
	/** Between hits, moves the voltages with the knobs and CV inputs. The last hit's velocity and
	variation stay added. */
	void follow(const Numbers& knobs, const std::array<Range, COLUMNS>& limits) {
		if (state != IDLE) return;
		for (int c = 0; c < COLUMNS; c++) held.volts[c] = limits[c].clamp(knobs[c] + held.shifts[c]);
	}
	/** Drops the hit in progress, but keeps its voltages. */
	void cancel() { state = IDLE; }

	/** Returns the trigger's voltage for this sample. */
	float process(float settleSeconds, float dt) {
		if (state == WAITING && time >= settleSeconds) {
			state = PULSING;
			time = 0.f;
		}
		else if (state == PULSING && time >= PULSE_SECONDS) {
			state = IDLE;
		}
		time += dt;
		return isPulsing() ? held.trigger : 0.f;
	}
	bool isPulsing() const { return state == PULSING; }

private:
	enum State { IDLE, WAITING, PULSING };
	State state = IDLE;
	Hit waiting;
	float time = 0.f;
};

} // namespace drumcv
