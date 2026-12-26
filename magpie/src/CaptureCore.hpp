// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// How Capture records a drum, hit by hit, free of Rack so it can be tested alone.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace capture {

constexpr int SLOTS = 8, DEFAULT_LAYERS = 4;
/** Digital full scale on an audio interface, as Rack has it. */
constexpr float FULL_SCALE_VOLTS = 10.f;
constexpr float HARDEST_VOLTS = 10.f;
/** Next to Drum CV's softest hit, but not 0 V, which can mean no velocity at all. */
constexpr float SOFTEST_VOLTS = 0.1f;

/** Even steps up from `softest` for the first take to 10 V for the last. */
inline float velocityOf(int take, int layers, float softest) {
	return layers > 1 ? softest + (HARDEST_VOLTS - softest) * take / (layers - 1) : HARDEST_VOLTS;
}

////////////////////
// Recording
////////////////////

/** One hit as it came in, from its trigger on. */
struct Recording {
	/** What VEL sends for it. */
	float velocity = HARDEST_VOLTS;
	/** Interleaved, with room for the longest take. */
	std::vector<float> samples;
	int frames = 0;
	/** The first frame that is louder than silence, or -1, and the one after the last. */
	int soundStart = -1, soundEnd = 0;
	bool clipped = false;
	/** It was still sounding at the longest length. */
	bool cut = false;
};

/** Triggers the drum once for each recording, and records each hit until silence.
Everything is allocated by prepare(), so process() can run on the audio thread. */
struct Recorder {
	static constexpr float TRIGGER_VOLTS = 5.f, TRIGGER_SECONDS = 0.010f;
	/** Listens to the noise this long before the first hit, in short windows. */
	static constexpr float NOISE_SECONDS = 0.3f, WINDOW_SECONDS = 0.05f;
	/** Sound is this much louder than the noise. */
	static constexpr float NOISE_MARGIN = 2.f;
	/** Long enough for Drum CV's wait, an audio interface and a slow attack. */
	static constexpr float LONGEST_DELAY_SECONDS = 1.f;
	/** Quiet for this long means that the sound has ended. */
	static constexpr float QUIET_SECONDS = 0.3f;
	/** Between hits. VEL already has the next velocity by then. */
	static constexpr float GAP_SECONDS = 0.15f;
	static constexpr float CLIP_VOLTS = 0.999f * FULL_SCALE_VOLTS;

	enum Status { RUNNING, DONE, NO_SOUND };

	std::vector<Recording> recordings;
	int channels = 1;
	/** The one being recorded. */
	int current = 0;
	float trigger = 0.f, velocity = HARDEST_VOLTS;

	void prepare(const std::vector<float>& velocities, int channels, float sampleRate, float silenceVolts, float longestSeconds) {
		*this = Recorder();
		this->channels = channels;
		rate = sampleRate;
		threshold = silenceVolts;
		longest = framesIn(longestSeconds);
		for (float volts : velocities) {
			Recording r;
			r.velocity = volts;
			r.samples.resize(size_t(framesIn(LONGEST_DELAY_SECONDS) + longest) * channels);
			recordings.push_back(std::move(r));
		}
		velocity = velocities.front();
	}

	float sampleRate() const { return rate; }

	/** Takes one frame of input. `trigger` and `velocity` are then what to send. */
	Status process(const float* in) {
		float loudness = 0;
		for (int c = 0; c < channels; c++) loudness = std::max(loudness, std::fabs(in[c]));
		if (phase == NOISE) listen(loudness);
		else if (phase == GAP) {
			if (++time >= framesIn(GAP_SECONDS)) startHit();
		}
		else return record(in, loudness);
		return RUNNING;
	}

private:
	enum Phase { NOISE, GAP, HIT };
	Phase phase = NOISE;
	float rate = 48000.f, threshold = 0.f;
	int longest = 0, time = 0;
	float windowPeak = 0.f, noise = INFINITY;
	bool wasFull = false;

	int framesIn(float seconds) const { return int(std::ceil(seconds * rate)); }

	void listen(float loudness) {
		windowPeak = std::max(windowPeak, loudness);
		time++;
		if (time % framesIn(WINDOW_SECONDS) == 0) {
			// The quietest window, in case an earlier hit is still ringing.
			noise = std::min(noise, windowPeak);
			windowPeak = 0;
		}
		if (time < framesIn(NOISE_SECONDS)) return;
		threshold = std::max(threshold, noise * NOISE_MARGIN);
		startHit();
	}

	void startHit() {
		phase = HIT;
		time = 0;
		wasFull = false;
		trigger = TRIGGER_VOLTS;
	}

	Status record(const float* in, float loudness) {
		Recording& r = recordings[current];
		std::copy(in, in + channels, &r.samples[size_t(r.frames) * channels]);
		r.frames++;
		if (r.frames >= framesIn(TRIGGER_SECONDS)) trigger = 0;
		if (loudness > threshold) {
			if (r.soundStart < 0) r.soundStart = r.frames - 1;
			r.soundEnd = r.frames;
		}
		// One full sample can be chance. A flat top can't.
		bool full = loudness >= CLIP_VOLTS;
		r.clipped |= full && wasFull;
		wasFull = full;

		if (r.soundStart < 0) return r.frames < framesIn(LONGEST_DELAY_SECONDS) ? RUNNING : finish(NO_SOUND);
		r.cut = r.frames - r.soundStart >= longest;
		if (!r.cut && r.frames - r.soundEnd < framesIn(QUIET_SECONDS)) return RUNNING;
		if (current + 1 == int(recordings.size())) return finish(DONE);
		current++;
		velocity = recordings[current].velocity;
		phase = GAP;
		time = 0;
		trigger = 0;
		return RUNNING;
	}

	Status finish(Status status) {
		trigger = 0;
		return status;
	}
};

////////////////////
// Hitting without recording
////////////////////

/** One hit on the drum, just to hear it. */
struct TestHit {
	/** VEL is there this long before the trigger, which also keeps two quick hits apart. */
	static constexpr float LEAD_SECONDS = 0.01f;
	/** Its slot stays lit this long. */
	static constexpr float LIT_SECONDS = 0.15f;

	/** The slot it is for, or -1 when it is over. */
	int slot = -1;
	float velocity = HARDEST_VOLTS;

	void start(int slot, float velocity) {
		this->slot = slot;
		this->velocity = velocity;
		seconds = 0;
	}
	/** Returns the trigger to send in this frame. */
	float process(float rate) {
		if (slot < 0) return 0;
		bool high = seconds >= LEAD_SECONDS && seconds < LEAD_SECONDS + Recorder::TRIGGER_SECONDS;
		seconds += 1 / rate;
		if (seconds >= LIT_SECONDS) slot = -1;
		return high ? Recorder::TRIGGER_VOLTS : 0;
	}

private:
	float seconds = 0;
};

////////////////////
// Takes
////////////////////

/** A finished one-shot, trimmed. It never changes, so any thread can read it. */
struct Take {
	static constexpr int BARS = 40;

	std::vector<float> samples; // interleaved volts
	int channels = 1;
	float rate = 48000.f;
	bool clipped = false, cut = false;
	/** What VEL sent for it. */
	float velocity = HARDEST_VOLTS;
	/** The loudest voltage, and that of each part, for drawing. */
	float peak = 0.f;
	std::vector<float> bars;

	int frames() const { return samples.size() / channels; }

	void measure() {
		bars.assign(BARS, 0.f);
		for (size_t i = 0; i < samples.size(); i++) {
			float& bar = bars[i * BARS / samples.size()];
			bar = std::max(bar, std::fabs(samples[i]));
		}
		peak = *std::max_element(bars.begin(), bars.end());
	}
};

/** Cuts a recording from just before its sound to just after it, with a short fade
at the end. */
inline Take makeTake(const Recording& r, int channels, float rate) {
	const float BEFORE_SECONDS = 0.001f, AFTER_SECONDS = 0.010f, FADE_SECONDS = 0.005f;
	int start = std::max(r.soundStart - int(BEFORE_SECONDS * rate), 0);
	int end = std::min(r.soundEnd + int(AFTER_SECONDS * rate), r.frames);
	Take take;
	take.channels = channels;
	take.rate = rate;
	take.clipped = r.clipped;
	take.cut = r.cut;
	take.velocity = r.velocity;
	take.samples.assign(r.samples.begin() + size_t(start) * channels, r.samples.begin() + size_t(end) * channels);
	int frames = end - start, fade = std::min(int(FADE_SECONDS * rate), frames);
	for (int i = 0; i < fade; i++) // the last frame is 0
		for (int c = 0; c < channels; c++) take.samples[size_t(frames - 1 - i) * channels + c] *= float(i) / fade;
	take.measure();
	return take;
}

////////////////////
// Choosing
////////////////////

/** Which takes are chosen, to drag or delete them together. */
struct Selection {
	bool chosen[SLOTS] = {};
	/** Where a range starts: the take clicked last, or -1. */
	int anchor = -1;

	void clear(int newAnchor = -1) {
		std::fill(chosen, chosen + SLOTS, false);
		anchor = newAnchor;
	}
	void toggle(int slot) {
		chosen[slot] = !chosen[slot];
		anchor = slot;
	}
	/** Chooses everything from the anchor to here, and nothing else. */
	void chooseTo(int slot) {
		int start = anchor < 0 ? slot : anchor;
		clear(start);
		for (int i = std::min(start, slot); i <= std::max(start, slot); i++) chosen[i] = true;
	}
	/** The take in this slot isn't the same any more. */
	void drop(int slot) {
		chosen[slot] = false;
		if (anchor == slot) anchor = -1;
	}
	std::vector<int> slots() const {
		std::vector<int> slots;
		for (int i = 0; i < SLOTS; i++)
			if (chosen[i]) slots.push_back(i);
		return slots;
	}
};

////////////////////
// Playing
////////////////////

struct Playlist {
	const Take* takes[SLOTS] = {};
	int slots[SLOTS] = {};
	int count = 0;

	void add(const Take* take, int slot) {
		takes[count] = take;
		slots[count++] = slot;
	}
};

/** Plays takes one after another, at the engine's rate whatever theirs is. */
struct TakePlayer {
	static constexpr float GAP_SECONDS = 0.25f;

	/** Starts at once. An empty list stops. */
	void play(const Playlist& list) {
		this->list = list;
		index = 0;
		position = 0;
		gap = 0;
	}
	/** The slot being played, or -1. */
	int slot() const { return index < list.count ? list.slots[index] : -1; }

	void process(float rate, float& left, float& right) {
		left = right = 0;
		if (slot() < 0) return;
		if (gap > 0) {
			gap -= 1 / rate;
			return;
		}
		const Take& take = *list.takes[index];
		int i = int(position);
		float part = position - i;
		auto at = [&](int channel) {
			auto sample = [&](int frame) { return frame < take.frames() ? take.samples[size_t(frame) * take.channels + channel] : 0.f; };
			return sample(i) + (sample(i + 1) - sample(i)) * part;
		};
		left = at(0);
		right = take.channels > 1 ? at(1) : left;
		position += take.rate / rate;
		if (position < take.frames()) return;
		index++;
		position = 0;
		gap = GAP_SECONDS;
	}

private:
	Playlist list;
	int index = 0;
	double position = 0;
	float gap = 0;
};

} // namespace capture
