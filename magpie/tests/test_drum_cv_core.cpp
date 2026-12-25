// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DrumCvCore.hpp"
#include "check.hpp"

using namespace drumcv;

static bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

static Hit hitOf(float volts, float trigger = 5) {
	Hit hit;
	hit.volts.fill(volts);
	hit.trigger = trigger;
	return hit;
}
static void play(Player& player, const Hit& hit) { player.hit(hit, hit); }

static std::array<Range, COLUMNS> rangesOf(Range range) {
	std::array<Range, COLUMNS> ranges;
	ranges.fill(range);
	return ranges;
}

static const float DT = 1 / 48000.f, SETTLE = 0.005f;

/** Counts samples until the trigger goes high, or low. */
static int samplesUntil(Player& player, bool high, float settle = SETTLE, float dt = DT) {
	for (int i = 0; i < 100000; i++)
		if ((player.process(settle, dt) > 0) == high) return i;
	return -1;
}

static void testRanges() {
	Range range(-5, 5);
	CHECK(range.clamp(-7) == -5 && range.clamp(7) == 5 && range.clamp(-1) == -1 && near(range.position(0), 0.5f) && range.position(-9) == 0);
	CHECK(Range(-10, 10).isValid() && Range(0, 0.1f).isValid() && Range(-3, -2).isValid() && Range(0.2f, 0.3f).isValid());
	CHECK(!Range(5, 0).isValid() && !Range(1, 1).isValid() && !Range(-10.5f, 0).isValid() && !Range(0, 11).isValid());
	CHECK(!Range(NAN, 5).isValid() && !Range(0, NAN).isValid());

	Columns columns = defaultColumns();
	CHECK(columns[0].label == "CV 1" && columns[9].label == "CV 10" && columns[0].range == Range(0, 5) && columns[0].used);
	columns[1].range = range;
	Settings s;
	s.volts.fill(-4);
	s.velocity.fill(-8);
	s.variation.fill(3);
	s.variation[2] = -1;
	s.trigger = 20;
	s.triggerVelocity = -20;
	clampSettings(s, columns);
	CHECK(s.volts[0] == 0 && s.volts[1] == -4 && s.velocity[0] == -5 && s.velocity[1] == -8);
	CHECK(s.variation[0] == 2.5f && s.variation[1] == 3 && s.variation[2] == 0 && s.trigger == 10 && s.triggerVelocity == -10);
}

static void testVelocity() {
	Settings s;
	s.volts.fill(3);
	s.velocity.fill(-1.5f);
	s.velocity[1] = 1.5f;
	s.trigger = 8;
	s.triggerVelocity = -3;
	auto at = [&](float hardness) { return makeHit(s, rangesOf(Range(0, 5)), hardness, {}); };
	// The softest hit is the knob, and the hardest has all of the amount.
	CHECK(at(0).volts[0] == 3 && at(0).volts[1] == 3 && at(0).trigger == 8);
	CHECK(at(1).volts[0] == 1.5f && at(1).volts[1] == 4.5f && at(1).trigger == 5);
	CHECK(near(at(1 / 3.f).volts[0], 2.5f) && near(at(1 / 3.f).volts[1], 3.5f) && near(at(1 / 3.f).trigger, 7));
	CHECK(hardnessOf(0) == 0 && hardnessOf(7) == 1);
	for (int i = 1; i < STRENGTHS; i++) CHECK(near(hardnessOf(i) - hardnessOf(i - 1), 1 / 7.f));
	CHECK(hardnessFromVelocity(10) == 1 && hardnessFromVelocity(0) == 0 && hardnessFromVelocity(5) == 0.5f);
	CHECK(hardnessFromVelocity(12) == 1 && hardnessFromVelocity(-3) == 0);
	// Held within the range, and the trigger within 0 to 10 V.
	s.velocity.fill(-4);
	s.velocity[1] = 4;
	s.triggerVelocity = -9;
	CHECK(at(1).volts[0] == 0 && at(1).volts[1] == 5 && at(1).trigger == 0);
	CHECK(at(0).volts[0] == 3 && at(0).volts[1] == 3 && at(0).trigger == 8);
	CHECK(makeHit(s, rangesOf(Range(0, 0)), 0.5f, {}).volts[0] == 0); // unused
}

static void testVariation() {
	Settings s;
	s.volts.fill(2);
	s.volts[1] = 4.95f;
	s.variation.fill(0.2f);
	s.variation[2] = 0;
	Random random, same;
	random.state = same.state = 7;
	float low = 9, high = -9, sum = 0;
	const int HITS = 10000;
	for (int i = 0; i < HITS; i++) {
		Numbers offsets = random.nextOffsets();
		CHECK(offsets == same.nextOffsets());
		for (float offset : offsets) CHECK(offset >= -1 && offset <= 1);
		Hit hit = makeHit(s, rangesOf(Range(0, 5)), 1, offsets);
		CHECK(std::fabs(hit.volts[0] - 2) <= 0.2001f && hit.volts[1] <= 5 && hit.volts[2] == 2 && hit.trigger == DEFAULT_TRIGGER);
		low = std::min(low, hit.volts[0]);
		high = std::max(high, hit.volts[0]);
		sum += hit.volts[0] - 2;
	}
	// It uses all of the range, evenly.
	CHECK(low < 1.81f && high > 2.19f && std::fabs(sum / HITS) < 0.01f);
	random.state = 8;
	CHECK(random.nextOffsets() != same.nextOffsets());
}

static void testEdge() {
	Edge edge;
	CHECK(!edge.process(10)); // high from the start, as when a patch opens
	CHECK(!edge.process(0) && !edge.process(0.9f) && edge.process(1) && !edge.process(5));
	CHECK(!edge.process(0.5f) && !edge.process(5)); // not low enough in between
	CHECK(!edge.process(0) && edge.process(5));
}

static void testOneHit() {
	for (float rate : {44100.f, 48000.f, 192000.f})
		for (float settle : {0.005f, 0.020f, 0.050f}) {
			Player player;
			CHECK(samplesUntil(player, true, settle, 1 / rate) == -1); // nothing without a hit
			play(player, hitOf(3, 8));
			CHECK(player.held.volts[0] == 3); // at once, before the trigger
			CHECK(std::fabs(samplesUntil(player, true, settle, 1 / rate) - settle * rate) <= 1.5f);
			CHECK(player.process(settle, 1 / rate) == 8 && player.isPulsing());
			CHECK(std::fabs(samplesUntil(player, false, settle, 1 / rate) + 2 - Player::PULSE_SECONDS * rate) <= 1.5f);
			CHECK(samplesUntil(player, true, settle, 1 / rate) == -1 && player.held.volts[0] == 3);
		}
}

static void testRetriggering() {
	auto run = [](Player& player, float seconds) {
		float last = 0;
		for (int i = 0; i < seconds / DT; i++) last = player.process(SETTLE, DT);
		return last;
	};
	const int WAIT = std::round(SETTLE / DT);

	// During the wait, other voltages start it again, and there is one trigger.
	Player player;
	play(player, hitOf(1));
	run(player, 0.004f);
	play(player, hitOf(2));
	CHECK(player.held.volts[0] == 2 && std::abs(samplesUntil(player, true) - WAIT) <= 1);
	samplesUntil(player, false);
	CHECK(samplesUntil(player, true) == -1);

	// The same voltages don't: the trigger comes when it would have.
	player = Player();
	play(player, hitOf(1));
	run(player, 0.004f);
	play(player, hitOf(1));
	CHECK(samplesUntil(player, true) < WAIT / 4);
	// Neither does only another variation, and the first one stays.
	player = Player();
	player.hit(hitOf(1), hitOf(1.1f));
	run(player, 0.004f);
	player.hit(hitOf(1), hitOf(0.9f));
	CHECK(player.held.volts[0] == 1.1f && samplesUntil(player, true) < WAIT / 4);
	// Hits every 2 ms still give triggers.
	player = Player();
	int pulses = 0;
	bool was = false;
	for (int i = 0; i < 48000; i++) {
		if (i % 96 == 0) play(player, hitOf(1));
		bool is = player.process(SETTLE, DT) > 0;
		pulses += is && !was;
		was = is;
	}
	CHECK(pulses > 100);

	// During the pulse, the trigger drops at once and comes again after a full wait.
	player = Player();
	play(player, hitOf(1));
	samplesUntil(player, true);
	CHECK(run(player, 0.003f) == 5);
	play(player, hitOf(1));
	CHECK(player.process(SETTLE, DT) == 0 && std::abs(samplesUntil(player, true) - WAIT) <= 2);
	CHECK(std::fabs(samplesUntil(player, false) - Player::PULSE_SECONDS / DT) <= 2);

	// Cancelled: no trigger, same voltages.
	play(player, hitOf(4));
	player.cancel();
	CHECK(samplesUntil(player, true) == -1 && player.held.volts[0] == 4);
}

static void testFollowing() {
	std::array<Range, COLUMNS> limits;
	limits[1] = Range(0, 0); // unused
	Settings s;
	s.volts.fill(3);
	s.velocity.fill(-1);
	s.variation.fill(0.5f);
	Numbers offsets;
	offsets.fill(0.5f);
	auto knob = [&](Player& player, float volts) {
		s.volts.fill(volts);
		player.follow(s.volts, limits);
		CHECK(player.held.volts[1] == 0);
		return player.held.volts[0];
	};

	// Before any hit, the knobs alone.
	Player player;
	CHECK(knob(player, 3) == 3 && knob(player, 2) == 2);

	// During the wait and the trigger the voltages are steady, then they catch up. The
	// hardest hit added -1 V, and its variation 0.25 V.
	knob(player, 3);
	player.hit(makeHit(s, limits, 1, {}), makeHit(s, limits, 1, offsets));
	CHECK(knob(player, 4) == 2.25f);
	CHECK(samplesUntil(player, true) > 0 && knob(player, 4) == 2.25f);
	CHECK(samplesUntil(player, false) > 0 && knob(player, 4) == 3.25f);

	// Beyond either end it stops, and comes back without losing what was added.
	CHECK(knob(player, 0.5f) == 0 && knob(player, 3) == 2.25f);
	s.velocity.fill(2.5f);
	CHECK(knob(player, 3) == 2.25f); // a ring waits for the next hit
	player.hit(makeHit(s, limits, 1, {}), makeHit(s, limits, 1, {}));
	samplesUntil(player, true);
	samplesUntil(player, false);
	CHECK(knob(player, 3) == 5 && knob(player, 4) == 5 && knob(player, 1) == 3.5f);

	// The softest hit added nothing, so then it's the knob alone.
	player.hit(makeHit(s, limits, 0, {}), makeHit(s, limits, 0, {}));
	samplesUntil(player, true);
	samplesUntil(player, false);
	CHECK(knob(player, 1) == 1 && knob(player, 4) == 4);
}

static void testCvInputs() {
	Settings s;
	s.volts.fill(1);
	s.velocity.fill(2);
	s.variation.fill(0.5f);
	CvInputs inputs;
	inputs.patched[0] = inputs.patched[1] = inputs.patched[2] = true;
	inputs.volts.fill(2);
	Numbers amounts = {};
	amounts[1] = amounts[3] = 1;
	amounts[2] = -0.5f;
	const Settings played = withInputs(s, inputs, amounts);
	// The knob plus the input times its amount, without the velocity and variation.
	CHECK(played.volts[0] == 1 && played.volts[1] == 3 && played.volts[2] == 0);
	for (int c = 0; c < 3; c++) CHECK(played.velocity[c] == 0 && played.variation[c] == 0);
	// Without a cable nothing changes.
	CHECK(played.volts[3] == 1 && played.velocity[3] == 2 && played.variation[3] == 0.5f);
	CHECK(withInputs(s, CvInputs(), amounts) == s);
	inputs.volts.fill(9);
	CHECK(makeHit(withInputs(s, inputs, amounts), rangesOf(Range(0, 5)), 1, {}).volts[1] == 5);
	CHECK(makeHit(withInputs(s, inputs, amounts), rangesOf(Range(0, 5)), 1, {}).volts[2] == 0);

	// An input that comes late still counts, and the trigger doesn't wait longer for it.
	Player player;
	play(player, hitOf(1));
	for (int i = 0; i < 24; i++) player.process(SETTLE, DT);
	player.takeLate(0, 4);
	CHECK(player.held.volts[0] == 4 && player.held.volts[1] == 1);
	for (int i = 0; i < 48; i++) player.process(SETTLE, DT);
	player.takeLate(0, 3);
	CHECK(player.held.volts[0] == 4);
	CHECK(std::fabs(samplesUntil(player, true) + 72 - SETTLE / DT) <= 2);
	player.takeLate(0, 3);
	CHECK(player.held.volts[0] == 4);
}

int main() {
	testRanges();
	testVelocity();
	testVariation();
	testEdge();
	testOneHit();
	testRetriggering();
	testFollowing();
	testCvInputs();
	printf("drum cv core: %d checks passed\n", checks);
}
