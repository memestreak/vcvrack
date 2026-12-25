// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// Capture's recording, trimming and playing, against a drum made of numbers.
#include <functional>
#include "CaptureCore.hpp"
#include "check.hpp"

using namespace capture;

static const float RATE = 48000, SILENCE = 0.01f; // -60 dB
static bool near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

/** A drum behind an audio interface. Its hits are as loud as their velocity. */
struct Drum {
	float delay = 0.02f, length = 0.2f, noise = 0, loudness = 0.5f;
	/** Plays only this many hits. */
	int working = 100;
	int hits = 0;
	std::vector<float> velocities;

	float lastTrigger = 0, volts = 0;
	double time = 0, start = -1;
	unsigned random = 1;

	float process(float trigger, float velocity) {
		time += 1 / RATE;
		if (trigger > 0 && lastTrigger == 0) {
			CHECK(trigger == 5);
			velocities.push_back(velocity);
			if (hits++ < working) {
				start = time;
				volts = velocity * loudness;
			}
		}
		lastTrigger = trigger;
		random = random * 1664525 + 1013904223;
		float hiss = noise * (random / 2147483648.f - 1);
		double t = time - start - delay;
		return hiss + (start < 0 || t < 0 || t > length ? 0 : volts * std::cos(t * 6283) * std::exp(-t / length * 4));
	}
};

struct Session {
	Recorder recorder;
	Drum drum;
	int frames = 0;
	int triggerFrames = 0;

	Session(std::vector<float> velocities, int channels = 1, float longest = 10) { recorder.prepare(velocities, channels, RATE, SILENCE, longest); }
	Recorder::Status run() {
		Recorder::Status status = Recorder::RUNNING;
		while (status == Recorder::RUNNING) {
			CHECK(++frames < 100 * RATE);
			float volts = drum.process(recorder.trigger, recorder.velocity), in[2] = {volts, volts / 2};
			triggerFrames += recorder.trigger > 0;
			status = recorder.process(in);
		}
		return status;
	}
	Take take(int i) { return makeTake(recorder.recordings[i], recorder.channels, RATE); }
};

static void testVelocities() {
	for (int layers = 2; layers <= SLOTS; layers++) {
		CHECK(velocityOf(layers - 1, layers, SOFTEST_VOLTS) == 10 && near(velocityOf(0, layers, SOFTEST_VOLTS), 0.1f));
		for (int i = 1; i < layers; i++) CHECK(near(velocityOf(i, layers, 2) - velocityOf(i - 1, layers, 2), 8.f / (layers - 1)));
	}
	CHECK(velocityOf(0, 1, SOFTEST_VOLTS) == 10);
	// Eight layers are Drum CV's eight strengths, within its 1%.
	for (int i = 0; i < 8; i++) CHECK(near(velocityOf(i, 8, SOFTEST_VOLTS) / 10, i / 7.f, 0.0101f));
}

static void testSequence() {
	std::vector<float> velocities = {10, 7, 4, 1};
	Session s(velocities, 2);
	CHECK(s.run() == Recorder::DONE);
	CHECK(s.drum.velocities == velocities && s.recorder.trigger == 0);
	CHECK(s.triggerFrames == 4 * 480); // 10 ms each
	for (int i = 0; i < 4; i++) {
		Take take = s.take(i);
		CHECK(take.velocity == velocities[i]);
		CHECK(take.channels == 2 && !take.clipped && !take.cut && near(take.peak, velocities[i] / 2, 0.02f));
		// From 1 ms before the sound. The delay is gone.
		int first = 0;
		while (std::fabs(take.samples[first * 2]) <= SILENCE) first++;
		CHECK(std::abs(first - 48) <= 1);
		CHECK(take.frames() > 0.05f * RATE && take.frames() < 0.25f * RATE);
		CHECK(take.samples.back() == 0 && near(take.samples[200], take.samples[201] * 2));
		CHECK(take.bars.size() == Take::BARS && take.bars[0] == take.peak && take.bars.back() < take.peak / 4);
	}
}

static void testDelaysAndNoise() {
	for (float delay : {0.f, 0.005f, 0.09f, 0.5f})
		for (float noise : {0.f, 0.005f, 0.1f}) {
			Session s({10, 10});
			s.drum.delay = delay;
			s.drum.noise = noise;
			CHECK(s.run() == Recorder::DONE);
			for (int i = 0; i < 2; i++) {
				Take take = s.take(i);
				const Recording& r = s.recorder.recordings[i];
				CHECK(std::abs(r.soundStart - delay * RATE) <= 3);
				// Hiss doesn't keep it going, and ends it earlier at most.
				CHECK(!take.cut && take.frames() < 0.25f * RATE && take.frames() > 0.05f * RATE);
			}
		}
}

static void testNoSound() {
	for (float noise : {0.f, 0.1f}) {
		Session s({10, 5});
		s.drum.working = 0;
		s.drum.noise = noise;
		CHECK(s.run() == Recorder::NO_SOUND && s.recorder.current == 0 && s.recorder.trigger == 0);
		CHECK(s.frames < 1.5f * RATE);
	}
	Session s({10, 5, 1});
	s.drum.working = 1;
	CHECK(s.run() == Recorder::NO_SOUND && s.recorder.current == 1);
}

static void testLongestAndClipping() {
	Session endless({10}, 1, 2);
	endless.drum.length = 100;
	CHECK(endless.run() == Recorder::DONE);
	Take cut = endless.take(0);
	CHECK(cut.cut && near(cut.frames() / RATE, 2, 0.01f) && cut.samples.back() == 0);

	// Quieter parts shorter than 0.3 s don't end a take.
	Recorder r;
	r.prepare({10}, 1, RATE, SILENCE, 10);
	int hit = 0;
	Recorder::Status status = Recorder::RUNNING;
	while (status == Recorder::RUNNING) {
		if (r.trigger > 0 || hit) hit++;
		float t = hit / RATE, in = (t > 0.1f && t < 0.2f) || (t > 0.4f && t < 0.5f) ? 1 : 0;
		status = r.process(&in);
	}
	CHECK(status == Recorder::DONE && near((r.recordings[0].soundEnd - r.recordings[0].soundStart) / RATE, 0.4f, 0.001f));

	for (float loudness : {0.95f, 1.5f}) {
		r.prepare({10}, 1, RATE, SILENCE, 10);
		hit = 0;
		do {
			if (r.trigger > 0 || hit) hit++;
			float in = hit && hit < 4800 ? std::max(-1.f, std::min(1.f, loudness * std::sin(hit * 0.05f))) * 10 : 0;
			status = r.process(&in);
		} while (status == Recorder::RUNNING);
		CHECK(makeTake(r.recordings[0], 1, RATE).clipped == (loudness > 1));
	}
}

static void testTestHit() {
	TestHit hit;
	CHECK(hit.process(RATE) == 0 && hit.slot == -1);
	hit.start(2, 3);
	int before = 0, high = 0;
	while (hit.process(RATE) == 0) before++;
	do high++; while (hit.process(RATE) == 5);
	CHECK(near(before / RATE, 0.01f, 0.001f) && near(high / RATE, 0.01f, 0.001f) && hit.slot == 2 && hit.velocity == 3);
	int rest = 0;
	for (; hit.slot >= 0; rest++) CHECK(hit.process(RATE) == 0);
	CHECK(near((before + high + rest) / RATE, 0.15f, 0.001f));

	// A second hit during the trigger makes it low first, so the drum hears both.
	hit.start(0, 10);
	while (hit.process(RATE) == 0) {}
	hit.start(1, 5);
	CHECK(hit.process(RATE) == 0 && hit.slot == 1 && hit.velocity == 5);
}

static void testPlayer() {
	Take mono, stereo;
	mono.samples.assign(480, 2);
	stereo.channels = 2;
	stereo.rate = RATE / 2;
	for (int i = 0; i < 480; i++) {
		stereo.samples.push_back(i);
		stereo.samples.push_back(-i);
	}
	Playlist list;
	list.add(&mono, 1);
	list.add(&stereo, 5);
	TakePlayer player;
	float left, right;
	player.process(RATE, left, right);
	CHECK(player.slot() == -1 && left == 0 && right == 0);
	player.play(list);
	for (int i = 0; i < 480; i++) {
		CHECK(player.slot() == 1);
		player.process(RATE, left, right);
		CHECK(left == 2 && right == 2);
	}
	CHECK(player.slot() == 5);
	int gap = 0;
	do player.process(RATE, left, right); while (left == 0 && ++gap < RATE);
	CHECK(near(gap / RATE, 0.25f, 0.001f));
	// At half the engine's rate, so it takes twice as long, with steps in between.
	CHECK(near(left, 0.5f) && near(right, -0.5f));
	player.process(RATE, left, right);
	CHECK(near(left, 1));
	int frames = 0;
	while (player.slot() == 5 && frames < RATE) {
		player.process(RATE, left, right);
		frames++;
	}
	CHECK(std::abs(frames - 957) <= 1);
	player.play(list);
	player.process(RATE, left, right);
	player.play(Playlist());
	player.process(RATE, left, right);
	CHECK(player.slot() == -1 && left == 0);
}

int main() {
	testVelocities();
	testSequence();
	testDelaysAndNoise();
	testNoSound();
	testLongestAndClipping();
	testTestHit();
	testPlayer();
	printf("capture core: %d checks passed\n", checks);
}
