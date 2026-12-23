#pragma once
// What a pad strip does to triggers and sound, free of Rack so it can be
// tested alone and shared by strips of any width.

namespace pad {

constexpr int MAX_CHANNELS = 16;
constexpr int TRIGGER_OUTS = 4;

/** Combines the trigger input with the button.
The input's voltage passes through untouched. A click adds one 10 V pulse, with
a short drop to 0 V first if the output is already high, so that a drum sees a
new hit even while the input is held. */
struct Trigger {
	static constexpr float PULSE_SECONDS = 0.010f, GAP_SECONDS = 0.001f;
	static constexpr float PULSE_VOLTS = 10.f;
	static constexpr float RISE_VOLTS = 1.f, FALL_VOLTS = 0.1f;

	bool inputHigh[MAX_CHANNELS] = {};
	bool buttonDown = false, outputHigh = false;
	float gap = 0.f, pulse = 0.f;

	/** Fills `channels` values of `out` and returns whether a hit began. */
	bool process(const float* in, int channels, bool button, float dt, float* out) {
		bool edge = false;
		for (int c = 0; c < MAX_CHANNELS; c++) {
			float v = c < channels ? in[c] : 0.f;
			if (!inputHigh[c] && v >= RISE_VOLTS)
				inputHigh[c] = edge = true;
			else if (inputHigh[c] && v <= FALL_VOLTS)
				inputHigh[c] = false;
		}
		bool click = button && !buttonDown;
		buttonDown = button;
		// The pulse hides the input, so an input hit during one starts it again.
		if (click || (edge && gap <= 0.f && pulse > 0.f)) {
			gap = outputHigh ? GAP_SECONDS : 0.f;
			pulse = PULSE_SECONDS;
		}

		bool inGap = gap > 0.f, inPulse = !inGap && pulse > 0.f;
		(inGap ? gap : pulse) -= dt;
		outputHigh = false;
		for (int c = 0; c < channels; c++) {
			out[c] = inGap ? 0.f : inPulse ? PULSE_VOLTS : in[c];
			outputHigh |= out[c] > FALL_VOLTS;
		}
		return click || edge;
	}
};

struct Stereo { float left, right; };

/** Sends sound from the inputs to the outputs, by which jacks have cables.
In: left alone is mono and feeds both sides; right alone stays on the right.
Out: left alone carries everything, as (L+R)/2 when both inputs are in use. */
inline Stereo routeAudio(bool inL, bool inR, bool outR, float l, float r) {
	if (!inL) l = 0.f;
	if (!inR) r = inL ? l : 0.f;
	if (!outR && inR) l = inL ? 0.5f * (l + r) : r;
	return {l, r};
}

} // namespace pad
