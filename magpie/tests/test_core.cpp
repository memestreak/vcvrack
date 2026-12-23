// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include <cmath>
#include <functional>
#include <vector>
#include "PadCore.hpp"
#include "check.hpp"

constexpr float DT = 1.f / 48000;
struct Run { int rises = 0, hits = 0, high = 0, firstRise = -1; std::vector<float> out; };

/** Runs one channel and counts the hits a drum would see. */
static Run run(int samples, std::function<float(int)> in, std::function<bool(int)> button) {
	pad::Trigger t;
	Run r;
	bool high = false;
	for (int i = 0; i < samples; i++) {
		float v = in(i), out;
		r.hits += t.process(&v, 1, button(i), DT, &out);
		if (!high && out >= 1.f) { high = true; r.rises++; if (r.firstRise < 0) r.firstRise = i; }
		else if (high && out <= 0.1f) high = false;
		r.high += out == 10.f;
		r.out.push_back(out);
	}
	return r;
}

int main() {
	auto none = [](int) { return 0.f; };
	auto noClick = [](int) { return false; };
	auto held = [](int i) { return i >= 100 ? 10.f : 0.f; };

	// The input comes out exactly as it went in, on the same sample.
	auto odd = [](int i) { return i % 700 < 48 ? 7.3f : i % 5 ? -0.02f : 0.f; };
	Run r = run(5000, odd, noClick);
	for (int i = 0; i < 5000; i++) CHECK(r.out[i] == odd(i));
	CHECK(r.rises == 8 && r.hits == 8);

	// One click is one 10 ms pulse of 10 V at once, however long it is held.
	for (int hold : {1, 48, 4000}) {
		r = run(6000, none, [=](int i) { return i >= 100 && i < 100 + hold; });
		CHECK(r.rises == 1 && r.hits == 1 && r.firstRise == 100);
		CHECK(std::abs(r.high - 480) <= 1 && r.out.back() == 0.f);
	}
	// Every click counts while the input is held high, at any level.
	for (float level : {2.f, 5.f, 10.f}) {
		r = run(20000, [=](int i) { return i >= 100 ? level : 0.f; }, [](int i) { return i > 3000 && i % 3000 < 500; });
		CHECK(r.rises == 1 + 6);
		CHECK(r.out.back() == level);
	}
	// A 1 ms trigger just before, during or just after a click's pulse still counts.
	for (int at : {2980, 3200, 3470}) {
		r = run(6000, [=](int i) { return i >= at && i < at + 48 ? 10.f : 0.f; }, [](int i) { return i >= 3000 && i < 3100; });
		CHECK(r.rises == 2);
	}
	// Both at the same instant are one hit.
	r = run(6000, held, [](int i) { return i >= 100 && i < 200; });
	CHECK(r.rises == 1 && r.hits == 1);

	// Channels stay apart, and a click fires all of them.
	pad::Trigger poly;
	float in[16], out[16];
	for (int c = 0; c < 16; c++) in[c] = c * 0.5f;
	poly.process(in, 16, false, DT, out);
	for (int c = 0; c < 16; c++) CHECK(out[c] == in[c]);
	for (int i = 0; i < 60; i++) poly.process(in, 16, true, DT, out);
	for (int c = 0; c < 16; c++) CHECK(out[c] == 10.f);

	// Every combination of audio cables: in L, in R, out R.
	float l = 3, q = 5;
	auto is = [](pad::Stereo s, float left, float right) { return s.left == left && s.right == right; };
	CHECK(is(pad::routeAudio(true, true, true, l, q), 3, 5));
	CHECK(is(pad::routeAudio(true, true, false, l, q), 4, 5));
	CHECK(is(pad::routeAudio(true, false, true, l, 0), 3, 3));
	CHECK(is(pad::routeAudio(true, false, false, l, 0), 3, 3));
	CHECK(is(pad::routeAudio(false, true, true, 0, q), 0, 5));
	CHECK(is(pad::routeAudio(false, true, false, 0, q), 5, 5));
	CHECK(is(pad::routeAudio(false, false, true, 9, 9), 0, 0));
	CHECK(is(pad::routeAudio(false, false, false, 9, 9), 0, 0));
	// The startup mute: gains over time for a sound, with hits at given samples.
	auto gains = [](std::function<float(int)> sound, std::function<bool(int)> hit) {
		pad::StartupMute mute;
		std::vector<float> g;
		for (int i = 0; i < 48000 * 4; i++) g.push_back(mute.process(std::fabs(sound(i)), hit(i), DT));
		return g;
	};
	auto firstAbove = [](const std::vector<float>& g, float level) {
		for (size_t i = 0; i < g.size(); i++) if (g[i] > level) return float(i * DT);
		return -1.f;
	};
	auto noHit = [](int) { return false; };
	auto near = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
	// Silence opens it after a quarter of a second, and a 0.6 s burst is never heard.
	CHECK(near(firstAbove(gains([](int) { return 0.f; }, noHit), 0), 0.25f));
	std::vector<float> g = gains([](int i) { return i < 28800 ? 5.f : 0.f; }, noHit);
	CHECK(near(firstAbove(g, 0), 0.65f) && near(firstAbove(g, 0.999f), 0.655f) && g.back() == 1.f);
	// A steady drone comes through after about three seconds.
	CHECK(std::fabs(firstAbove(gains([](int) { return 5.f; }, noHit), 0) - 3.f) < 0.05f);
	// A real hit opens it at once, at full level, but not in the first moments.
	g = gains([](int i) { return i < 28800 ? 5.f : 0.f; }, [](int i) { return i == 0 || i == 14400; });
	CHECK(g[14399] == 0.f && g[14400] == 1.f);

	// Velocity: full before any hit, the new value on the hit itself, then held.
	pad::VelocityHold a, b;
	CHECK(a.process(3, false, DT) == 10.f);
	CHECK(a.process(0.08f, true, DT) == 0.08f);
	for (int i = 0; i < 480; i++) a.process(0.08f, false, DT);
	// Another pad's hit on the same cable, 10 ms later, changes only that pad.
	CHECK(b.process(9, true, DT) == 9.f && a.process(9, false, DT) == 0.08f);
	// A velocity that comes up to a millisecond late still counts; later doesn't.
	a.process(2, true, DT);
	for (int i = 0; i < 20; i++) a.process(2, false, DT);
	CHECK(a.process(7, false, DT) == 7.f);
	for (int i = 0; i < 48; i++) a.process(7, false, DT);
	CHECK(a.process(1, false, DT) == 7.f);
	CHECK(a.process(-3, true, DT) == 0.f && a.process(12, true, DT) == 10.f);

	printf("core: %d checks passed\n", checks);
}
