// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// Writes the panel SVGs. Rack's SVG renderer draws no text, so the
// lettering becomes outlines here. Usage: make_panel <font folder> <res folder>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
#include "Layout.hpp"
#include "Cv8Layout.hpp"
#include "DrumCvLayout.hpp"
#include "CaptureLayout.hpp"

using namespace standard;
namespace dr = drumcvlayout;

static std::string num(float v) {
	char s[32];
	snprintf(s, sizeof s, "%.3f", v);
	return s;
}

/** One closed outline of a letter. */
struct Contour {
	std::string d;
	std::vector<Point> points;

	float area() const {
		float sum = 0;
		for (size_t i = 0; i < points.size(); i++) {
			Point a = points[i], b = points[(i + 1) % points.size()];
			sum += a.x * b.y - b.x * a.y;
		}
		return sum / 2;
	}
	/** Where a straight-sided outline crosses itself around one short edge, as at
	the tip of an A, replaces that edge with the crossing point. NanoVG takes such
	an outline for a convex shape and fills it solid. */
	void uncross() {
		if (d.find_first_of("QC") != std::string::npos) return;
		if (points.front().x == points.back().x && points.front().y == points.back().y) points.pop_back();
		size_t n = points.size();
		for (size_t i = 0; n > 4 && i < n; i++) {
			Point a = points[i], b = points[(i + 1) % n], c = points[(i + 2) % n], e = points[(i + 3) % n];
			float ux = b.x - a.x, uy = b.y - a.y, vx = e.x - c.x, vy = e.y - c.y;
			float cross = ux * vy - uy * vx;
			if (cross == 0) continue;
			float s = ((c.x - a.x) * vy - (c.y - a.y) * vx) / cross, t = ((c.x - a.x) * uy - (c.y - a.y) * ux) / cross;
			if (s <= 0 || s >= 1 || t <= 0 || t >= 1) continue;
			points[(i + 1) % n] = {a.x + s * ux, a.y + s * uy};
			points.erase(points.begin() + (i + 2) % n);
			n--;
		}
		d.clear();
		for (Point p : points) d += (d.empty() ? "M" : "L") + num(p.x) + " " + num(p.y) + " ";
	}
	bool surrounds(const Contour& other) const {
		auto range = [](const Contour& c) {
			Rect r{1e9f, 1e9f, -1e9f, -1e9f}; // w and h hold the far corner
			for (Point p : c.points)
				r = {std::min(r.x, p.x), std::min(r.y, p.y), std::max(r.w, p.x), std::max(r.h, p.y)};
			return r;
		};
		Rect a = range(*this), b = range(other);
		return a.x <= b.x && a.y <= b.y && a.w >= b.w && a.h >= b.h;
	}
};

struct Font {
	std::vector<unsigned char> data;
	stbtt_fontinfo info;
	Font(const std::string& path) {
		std::ifstream file(path, std::ios::binary);
		data.assign(std::istreambuf_iterator<char>(file), {});
		if (data.empty() || !stbtt_InitFont(&info, data.data(), 0)) {
			fprintf(stderr, "Can't read font %s\n", path.c_str());
			exit(1);
		}
	}
	/** Text centered on (cx, cy), as a browser centers a line of it. */
	std::string centered(const std::string& text, float cx, float cy, float size, const char* color) const {
		return line(text, cx, 0.5f, cy, size, color);
	}
	/** Text that starts at x. */
	std::string from(const std::string& text, float x, float cy, float size, const char* color) const {
		return line(text, x, 0.f, cy, size, color);
	}
	/** Text that ends at x. */
	std::string until(const std::string& text, float x, float cy, float size, const char* color) const {
		return line(text, x, 1.f, cy, size, color);
	}

private:
	/** `align` is the part of the width that goes to the left of `atX`. */
	std::string line(const std::string& text, float atX, float align, float cy, float size, const char* color) const {
		float scale = stbtt_ScaleForMappingEmToPixels(&info, size);
		int ascent, descent, gap, advance, bearing;
		stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
		float width = 0;
		for (size_t i = 0; i < text.size(); i++) {
			stbtt_GetCodepointHMetrics(&info, text[i], &advance, &bearing);
			width += advance + (i + 1 < text.size() ? stbtt_GetCodepointKernAdvance(&info, text[i], text[i + 1]) : 0);
		}
		float x = atX - width * scale * align, y = cy + (ascent + descent) * scale / 2;
		std::string paths;
		for (size_t i = 0; i < text.size(); i++) {
			stbtt_vertex* v;
			int n = stbtt_GetCodepointShape(&info, text[i], &v);
			std::vector<Contour> contours;
			auto add = [&](const char* command, std::initializer_list<Point> points) {
				if (*command == 'M') contours.push_back({});
				contours.back().d += command;
				for (Point p : points) {
					Point q{x + p.x * scale, y - p.y * scale};
					contours.back().d += num(q.x) + " " + num(q.y) + " ";
					contours.back().points.push_back(q);
				}
			};
			for (int j = 0; j < n; j++) {
				Point to{float(v[j].x), float(v[j].y)}, c{float(v[j].cx), float(v[j].cy)}, c1{float(v[j].cx1), float(v[j].cy1)};
				if (v[j].type == STBTT_vmove) add("M", {to});
				if (v[j].type == STBTT_vline) add("L", {to});
				if (v[j].type == STBTT_vcurve) add("Q", {c, to});
				if (v[j].type == STBTT_vcubic) add("C", {c, c1, to});
			}
			for (Contour& contour : contours) contour.uncross();
			// Letters such as A are overlapping solid shapes, and Rack would cut
			// a hole where they overlap. So each solid is a path of its own, with
			// only its own holes, which run the other way round.
			for (const Contour& solid : contours) {
				if (solid.area() < 0) continue;
				std::string d = solid.d + "Z";
				for (const Contour& hole : contours)
					if (hole.area() < 0 && solid.surrounds(hole)) d += hole.d + "Z";
				paths += "<path fill=\"" + std::string(color) + "\" d=\"" + d + "\"/>\n";
			}
			stbtt_FreeShape(&info, v);
			stbtt_GetCodepointHMetrics(&info, text[i], &advance, &bearing);
			x += scale * (advance + (i + 1 < text.size() ? stbtt_GetCodepointKernAdvance(&info, text[i], text[i + 1]) : 0));
		}
		return paths;
	}
};

static std::string rect(Rect r, float radius, const char* color) {
	return "<rect x=\"" + num(r.x) + "\" y=\"" + num(r.y) + "\" width=\"" + num(r.w) + "\" height=\"" + num(r.h)
		+ "\" rx=\"" + num(radius) + "\" fill=\"" + color + "\"/>\n";
}

/** The dark edge of a text box. */
constexpr float BORDER = 2;

/** A black box for text, with the edge of VCV's own displays: thin light lines inside
a dark border, at the top and bottom. Their gray gradient is left out on purpose. */
static std::string textBox(Rect r, float radius = 3) {
	auto line = [&](float y, float inset, const char* color, const char* opacity) {
		return "<rect x=\"" + num(r.x + inset) + "\" y=\"" + num(y) + "\" width=\"" + num(r.w - 2 * inset)
			+ "\" height=\"1\" fill=\"" + color + "\" fill-opacity=\"" + opacity + "\"/>\n";
	};
	std::string s = line(r.y - 1, radius, "#000000", "0.24") + line(r.y + r.h, radius, "#ffffff", "0.08");
	s += rect(r, radius, "#090807");
	return s + line(r.y + BORDER, BORDER, "#ffffff", "0.2") + line(r.y + r.h - BORDER - 1, BORDER, "#ffffff", "0.12");
}

static void write(const std::string& path, float w, float h, const std::string& body) {
	std::string size = "width=\"" + num(w) + "\" height=\"" + num(h) + "\" viewBox=\"0 0 " + num(w) + " " + num(h) + "\"";
	std::ofstream(path) << "<svg xmlns=\"http://www.w3.org/2000/svg\" " << size << ">\n" << body << "</svg>\n";
}

constexpr const char* DIVIDER = "#35312d";
/** The lines around Drum CV's trigger and its touch strip, and from its knobs to their jacks. */
constexpr const char* OUTLINE = "#6b6661";
/** The line above a row of a text box, as on VCV's Audio 8. */
static std::string divider(Rect box, Rect row) { return rect({box.x, row.y - 0.5f, box.w, 1}, 0, DIVIDER); }

static std::string drawLogo(float panelWidth, const char* color) {
	const Rect place = logo(panelWidth);
	return "<g transform=\"translate(" + num(place.x) + " " + num(place.y) + ") scale(" + num(place.w / 44) + ")\"><path fill=\""
		+ color + "\" d=\"M0 0L21.335 31.63L12.99 44L0 44ZM44 0L44 44L14.32 44Z\"/></g>\n";
}

/** The part of an outline to the right of `x`, or to the left of it. */
static std::vector<Point> cut(const std::vector<Point>& outline, float x, bool right) {
	auto keeps = [&](Point p) { return right ? p.x >= x : p.x <= x; };
	std::vector<Point> part;
	for (size_t i = 0; i < outline.size(); i++) {
		const Point a = outline[i], b = outline[(i + 1) % outline.size()];
		if (keeps(a)) part.push_back(a);
		if (keeps(a) != keeps(b)) part.push_back({x, a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x)});
	}
	return part;
}

/** A perched magpie of straight lines and arcs that faces right. Its head is around the origin. */
static std::vector<Point> magpie() {
	std::vector<Point> outline{{-17.74f, 13.5f}};
	auto arc = [&](float x, float y, float radius, float from, float to, int steps) {
		for (int i = 0; i <= steps; i++) {
			const float angle = (from + (to - from) * i / steps) * float(M_PI) / 180;
			outline.push_back({x + radius * std::cos(angle), y + radius * std::sin(angle)});
		}
	};
	arc(0, 0, 3, 225, 325, 8);
	for (Point p : {Point{6, 0.5f}, Point{2.95f, 1.1f}, Point{3, 3.5f}}) outline.push_back(p); // the beak
	arc(-2, 3.5f, 5, 0, 140, 12);
	for (Point p : {Point{-8.4f, 6.9f}, Point{-14.4f, 13.5f}}) outline.push_back(p); // under the tail
	return outline;
}

/** Drum CV's touch strip: three rows of magpies that face right and left in turn, as
closely packed as they go. Their eyes are copper contacts. */
static std::string touchStrip(Rect strip) {
	const float EDGE = 2.3f, SCALE = (strip.h - 2 * EDGE) / 45.5f;
	// In the magpie's own units: from one bird to the next, from one row to the next, and how far the rows
	// that face left are moved.
	const float STEP = 14.4f, ROW = 14.45f, SHIFT = 5.53f, TOP = 3.05f;
	const float left = strip.x + EDGE, right = strip.x + strip.w - EDGE;
	const std::vector<Point> outline = magpie();
	std::string birds, eyes;
	auto circle = [&](float x, float y, float radius, const char* color) {
		eyes += "<circle cx=\"" + num(x) + "\" cy=\"" + num(y) + "\" r=\"" + num(radius * SCALE) + "\" fill=\"" + color + "\"/>\n";
	};
	for (int row = 0; row < 3; row++) {
		const float facing = row == 1 ? -1 : 1, y = strip.y + EDGE + SCALE * (TOP + row * ROW);
		for (int column = -2; column < strip.w / (STEP * SCALE) + 2; column++) {
			const float x = left + SCALE * (column * STEP + (row == 1 ? SHIFT : 0));
			std::vector<Point> bird;
			for (Point p : outline) bird.push_back({x + facing * SCALE * p.x, y + SCALE * p.y});
			bird = cut(cut(bird, left, true), right, false);
			if (bird.size() < 3) continue;
			// Each bird is a path of its own, because in one path Rack could take some for holes in others.
			birds += "<path fill=\"#d6d1cc\" d=\"";
			for (size_t i = 0; i < bird.size(); i++) birds += (i ? "L" : "M") + num(bird[i].x) + " " + num(bird[i].y);
			birds += "Z\"/>\n";
			const float eyeX = x + facing * 0.35f * SCALE, eyeY = y + 0.25f * SCALE, RING = 1.26f;
			if (eyeX - RING * SCALE < left || eyeX + RING * SCALE > right) continue;
			circle(eyeX, eyeY, RING, "#0b0a09");
			circle(eyeX, eyeY, 0.84f, "#cf7638");
			circle(eyeX - 0.2f * SCALE, eyeY - 0.25f * SCALE, 0.4f, "#f3ac77");
		}
	}
	const float LINE = dr::TRIGGER_BOX_LINE;
	const Rect inside{strip.x + LINE, strip.y + LINE, strip.w - 2 * LINE, strip.h - 2 * LINE};
	return rect(strip, 3, OUTLINE) + rect(inside, 3 - LINE, "#0b0a09") + birds + eyes;
}

int main(int argc, char** argv) {
	if (argc != 3) return 2;
	std::string fonts = argv[1], res = argv[2];
	Font semi(fonts + "/Manrope-SemiBold.ttf"), bold(res + "/fonts/Manrope-Bold.ttf");
	Font wordmark(fonts + "/SpaceGrotesk-Medium.ttf"); // as in the Magpie logo
	// The sampler's own orange, #e4632d, looks red in thin letters on these panels.
	const char *ink = "#e8e8e7", *field = "#090807", *plate = "#403c38", *orange = "#f08a3c", *blue = "#7fb0e6", *lavender = "#b69cf0";

	std::string p = rect({0, 0, WIDTH, HEIGHT}, 0, "#23201e");
	p += drawLogo(WIDTH, ink);
	p += wordmark.centered("PAD STRIP", 60, TITLE, 9, "#bbb8b6");
	p += textBox(TEXTS) + divider(TEXTS, NOTES);
	auto heading = [&](const char* text, float y, const char* color) {
		p += bold.centered(text, 60, y, 8, color);
		p += rect({8, y - 0.5f, 26, 1}, 0, color) + rect({86, y - 0.5f, 26, 1}, 0, color);
	};
	auto label = [&](const char* text, float x, float y) { p += semi.centered(text, x, y, 7.5f, ink); };
	heading("TRIGGER", TRIG_HEADING, orange);
	p += rect(TRIG_PLATE, 3, plate);
	label("IN", TRIG_IN.x, TRIG_LABELS);
	label("TRIG", BUTTON.x, BUTTON_LABEL);
	label("OUT", 84, TRIG_LABELS);
	heading("VELOCITY", VELOCITY_HEADING, lavender);
	p += rect(VELOCITY_PLATE, 3, plate);
	label("IN", VELOCITY_IN.x, VELOCITY_LABELS);
	label("OUT", VELOCITY_OUT[1].x, VELOCITY_LABELS);
	heading("AUDIO", AUDIO_HEADING, blue);
	p += rect(AUDIO_PLATE, 3, plate);
	label("IN", 60, AUDIO_IN_LABEL);
	label("OUT", 60, AUDIO_OUT_LABEL);
	for (float y : AUDIO_LABELS) {
		label("L/MONO", AUDIO_IN[0].x, y);
		label("R", AUDIO_IN[1].x, y);
	}
	write(res + "/PadStrip.svg", WIDTH, HEIGHT, p);

	// CV 8
	namespace ad = cv8layout;
	const char *soft = "#bbb8b6";
	auto dot = [](float x, float y, float r, const char* color) {
		return "<circle cx=\"" + num(x) + "\" cy=\"" + num(y) + "\" r=\"" + num(r) + "\" fill=\"" + color + "\"/>\n";
	};
	auto wideHeading = [&](const char* text, float y, const char* color) {
		p += bold.centered(text, 90, y, 8, color);
		p += rect({8, y - 0.5f, 44, 1}, 0, color) + rect({128, y - 0.5f, 44, 1}, 0, color);
	};
	p = rect({0, 0, ad::WIDTH, HEIGHT}, 0, "#23201e") + drawLogo(ad::WIDTH, ink);
	p += wordmark.centered("CV 8", 90, TITLE, 9, soft);
	p += textBox(ad::AUDIO);
	for (const Rect& row : {ad::DEVICE, ad::RATE, ad::OUT_RANGE}) p += divider(ad::AUDIO, row);
	p += rect({ad::BLOCK.x - 0.5f, ad::BLOCK.y, 1, 2 * ad::ROW - BORDER - 1}, 0, DIVIDER);
	p += bold.centered("OUT", ad::OUT_LABEL.x, ad::OUT_LABEL.y, 8, orange) + bold.centered("IN", ad::IN_LABEL.x, ad::IN_LABEL.y, 8, blue);
	wideHeading("TO DEVICE", ad::TO_HEADING, orange);
	wideHeading("FROM DEVICE", ad::FROM_HEADING, blue);
	p += rect(ad::FROM_PLATE, 3, plate);
	for (int i = 0; i < 8; i++) {
		std::string number = std::to_string(i + 1);
		label(number.c_str(), ad::toJack(i).x + ad::TO_NUMBER, ad::toJack(i).y - ad::LABEL_UP);
		label(number.c_str(), ad::fromJack(i).x + ad::FROM_NUMBER, ad::fromJack(i).y - ad::LABEL_UP);
	}
	// In capitals, because Rack fills in the small g of this font.
	p += dot(16, ad::LEGEND, 3, "#ff4038") + semi.centered("POSITIVE", 39, ad::LEGEND, 6.5f, soft);
	p += dot(69, ad::LEGEND, 3, "#4a7dff") + semi.centered("NEGATIVE", 93, ad::LEGEND, 6.5f, soft);
	p += rect({126, ad::LEGEND - 1.75f, 9, 3.5f}, 1.2f, "#ffc531") + semi.centered("CLIP", 147, ad::LEGEND, 6.5f, soft);
	write(res + "/Cv8.svg", ad::WIDTH, HEIGHT, p);

	// Drum CV. DrumCvScreen draws the rest.
	auto rules = [&](float y, float gap, float width) { // beside a heading `gap` wide
		float w = (width - gap) / 2 - 8;
		p += rect({8, y - 0.5f, w, 1}, 0, orange) + rect({width - 8 - w, y - 0.5f, w, 1}, 0, orange);
	};
	auto caption = [&](const char* text, float x, float y) { p += semi.centered(text, x, y, dr::CAPTION_TEXT, soft); };
	p = rect({0, 0, dr::WIDTH, HEIGHT}, 0, "#23201e") + drawLogo(dr::WIDTH, ink);
	p += wordmark.centered("DRUM CV", dr::WIDTH / 2, TITLE, 9, soft);
	p += semi.from("MODULE", dr::MODULE.x, dr::DISPLAY_CAPTIONS, dr::CAPTION_TEXT, soft);
	p += semi.from("SOUND", dr::SOUND.x, dr::DISPLAY_CAPTIONS, dr::CAPTION_TEXT, soft);
	p += textBox(dr::TEXTS) + divider(dr::TEXTS, dr::NOTE);
	p += rect({dr::SOUND.x - 0.5f, dr::SOUND.y + BORDER + 1, 1, dr::SOUND.h - BORDER - 1}, 0, DIVIDER);
	p += bold.centered("PLAY", dr::WIDTH / 2, dr::PLAY_HEADING, dr::HEADING_TEXT, orange);
	p += bold.centered("SOUND", dr::WIDTH / 2, dr::SOUND_HEADING, dr::HEADING_TEXT, orange);
	rules(dr::PLAY_HEADING, 44, dr::WIDTH);
	rules(dr::SOUND_HEADING, 52, dr::WIDTH);
	const Rect strip = dr::STRENGTH_STRIP;
	p += touchStrip(strip) + semi.from("SOFT", strip.x, dr::PLAY_CAPTIONS, dr::CAPTION_TEXT, soft);
	caption("STRENGTH", strip.x + strip.w / 2, dr::PLAY_CAPTIONS);
	p += semi.until("HARD", strip.x + strip.w, dr::PLAY_CAPTIONS, dr::CAPTION_TEXT, soft);
	label("VELOCITY", dr::VELOCITY_IN.x, dr::PLAY_CAPTIONS);
	caption("VARIATION MODE", dr::MODE_SWITCH.x, dr::PLAY_CAPTIONS);
	const Rect box = dr::TRIGGER_BOX;
	const float edge = dr::TRIGGER_BOX_LINE;
	const Rect inside{box.x + edge, box.y + edge, box.w - 2 * edge, box.h - 2 * edge}, trigOut = dr::TRIGGER_OUT_PLATE;
	const float corner = 4 - edge;
	p += rect(box, 4, OUTLINE) + rect(inside, corner, "#23201e");
	// Round at the bottom like the box, and square at the top, where it crosses the box.
	p += rect(trigOut, corner, plate) + rect({trigOut.x, trigOut.y, trigOut.w, trigOut.h / 2}, 0, plate);
	label("TRIG", dr::columnX(0), dr::LABELS); // the CVs' names can change, so the module draws them
	p += rect(dr::OUT_PLATE, 3, plate) + bold.centered("CV OUT", dr::OUT_PLATE.x + dr::OUT_PLATE.w / 2, dr::OUT_HEADING, dr::HEADING_TEXT, orange);
	for (int i = 0; i <= 10; i++) {
		// The knob and the jack cover the ends.
		const float x = dr::columnX(i) - dr::JOIN_WIDTH / 2, above = dr::LABELS - dr::JOIN_GAP, below = dr::LABELS + dr::JOIN_GAP;
		p += rect({x, dr::KNOBS, dr::JOIN_WIDTH, above - dr::KNOBS}, 0, OUTLINE) + rect({x, below, dr::JOIN_WIDTH, dr::IN_JACKS - below}, 0, OUTLINE);
	}
	label("OUT", dr::columnX(0), dr::TRIG_OUT_LABEL);
	for (int i = 1; i <= 10; i++) {
		const std::string number = std::to_string(i);
		for (float y : {dr::KNOB_NUMBERS, dr::OUT_LABELS}) label(number.c_str(), dr::columnX(i), y);
	}
	write(res + "/DrumCv.svg", dr::WIDTH, HEIGHT, p);

	// Capture. CaptureScreen draws the rest.
	namespace cl = capturelayout;
	p = rect({0, 0, cl::WIDTH, HEIGHT}, 0, "#23201e") + drawLogo(cl::WIDTH, ink);
	p += wordmark.centered("CAPTURE", cl::WIDTH / 2, TITLE, 9, soft);
	p += textBox(cl::NAME) + textBox(cl::LAYERS);
	caption("LAYERS", cl::LAYERS.x + cl::LAYERS.w / 2, cl::SETTING_CAPTIONS);
	caption("VARIATION MODE", cl::MODE_SWITCH.x, cl::SETTING_CAPTIONS);
	p += bold.centered("TAKES", cl::WIDTH / 2, cl::TAKES_HEADING, cl::HEADING_TEXT, orange);
	rules(cl::TAKES_HEADING, 48, cl::WIDTH);
	for (int i = 0; i < 8; i++) p += rect(cl::slot(i), 3, field);
	p += rect(cl::AUDIO_OUT_PLATE, 3, plate) + rect(cl::TO_DRUM_PLATE, 3, plate);
	caption("TO DRUM", cl::TO_DRUM_MIDDLE, cl::GROUP_CAPTIONS);
	caption("AUDIO IN", cl::AUDIO_IN_MIDDLE, cl::GROUP_CAPTIONS);
	caption("AUDIO OUT", cl::AUDIO_OUT_MIDDLE, cl::GROUP_CAPTIONS);
	p += semi.from("TRIG IN", cl::TRIG_IN_LABEL, cl::TRIG_IN.y, cl::LABEL_TEXT, ink);
	label("TRIG", cl::TRIG, cl::JACK_LABELS);
	label("VEL", cl::VELOCITY, cl::JACK_LABELS);
	label("L", cl::IN_LEFT, cl::JACK_LABELS);
	label("R", cl::IN_RIGHT, cl::JACK_LABELS);
	label("L", cl::OUT_LEFT, cl::JACK_LABELS);
	label("R", cl::OUT_RIGHT, cl::JACK_LABELS);
	write(res + "/Capture.svg", cl::WIDTH, HEIGHT, p);
}
