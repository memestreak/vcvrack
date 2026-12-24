// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// Draws the panel with Rack's own SVG and text code in an unseen window, and
// saves a PNG. Usage: test_draw <file.png>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <nanovg.h>
#define NANOVG_GL2
#include <nanovg_gl.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb_image_write.h>
#include "AdatLayout.hpp"
#include "AdatScreen.hpp"
#include "Layout.hpp"
#include "TextBox.hpp"
#include "check.hpp"

using namespace rack;
using namespace standard;
Plugin* pluginInstance = nullptr;

int main(int argc, char** argv) {
	CHECK(argc == 2);
	CHECK(glfwInit());
	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
	const int SCALE = 3, GAP = 20, ADAT_X = 6 * WIDTH + 5 * GAP, W = (ADAT_X + 2 * adatlayout::WIDTH + GAP) * SCALE, H = HEIGHT * SCALE;
	GLFWwindow* window = glfwCreateWindow(W, H, "", NULL, NULL);
	CHECK(window);
	glfwMakeContextCurrent(window);
	glewExperimental = GL_TRUE;
	CHECK(glewInit() == GLEW_OK);
	NVGcontext* vg = nvgCreateGL2(NVG_ANTIALIAS | NVG_STENCIL_STROKES);
	CHECK(vg);
	Context* context = new Context;
	contextSet(context);
	context->event = new widget::EventState;
	int font = nvgCreateFont(vg, "manrope", "res/fonts/Manrope-Medium.ttf");
	CHECK(font >= 0);

	auto load = [](const char* file) {
		auto* svg = new window::Svg;
		svg->loadFile(file);
		return svg;
	};
	window::Svg *panel = load("res/PadStrip.svg"), *trigger = load("res/JackTrigger.svg"), *sending = load("res/JackSending.svg"), *audio = load("res/JackAudio.svg"), *velocity = load("res/JackVelocity.svg");
	CHECK(panel->getSize().x == WIDTH && panel->getSize().y == HEIGHT);

	std::vector<Point> round = {TRIG_IN, BUTTON, VELOCITY_IN};
	for (Point p : TRIG_OUT) round.push_back(p);
	for (Point p : VELOCITY_OUT) round.push_back(p);
	for (Point p : AUDIO_IN) round.push_back(p);
	for (Point p : AUDIO_OUT) round.push_back(p);
	for (size_t i = 0; i < round.size(); i++)
		for (size_t k = 0; k < i; k++)
			CHECK(std::hypot(round[i].x - round[k].x, round[i].y - round[k].y) >= JACK_SIZE);

	GLuint fbo, buffers[2];
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glGenRenderbuffers(2, buffers);
	glBindRenderbuffer(GL_RENDERBUFFER, buffers[0]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers[0]);
	glBindRenderbuffer(GL_RENDERBUFFER, buffers[1]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, H);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
	CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
	glViewport(0, 0, W, H);
	glClearColor(0.95f, 0.96f, 0.97f, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	nvgBeginFrame(vg, W, H, 1);
	nvgScale(vg, SCALE, SCALE);

	const char* longNotes = "Tune low, short decay.\n\nThe second layer is the click. Keep it quiet, and check it "
		"against the closed hat.\nTry the noise at half, then bring up the snap until it cuts through the mix.";
	const char* names[] = {"Kick Drum", "Side Stick 2", "Crash Cymbal", "Snare Drum, long name"};
	const char* threeLines = "Tune low\nShort decay\nSnap about 3/4";
	for (int side = 0; side < 4; side++) {
		bool editing = side == 3;
		nvgSave(vg);
		nvgTranslate(vg, side * (WIDTH + GAP), 0);
		window::svgDraw(vg, panel->handle);
		auto jack = [&](Point p, window::Svg* svg) {
			nvgSave(vg);
			nvgTranslate(vg, p.x - JACK_SIZE / 2, p.y - JACK_SIZE / 2);
			window::svgDraw(vg, svg->handle);
			nvgRestore(vg);
		};
		jack(TRIG_IN, trigger);
		for (Point p : TRIG_OUT) jack(p, trigger);
		jack(VELOCITY_IN, velocity);
		for (Point p : VELOCITY_OUT) jack(p, velocity);
		for (Point p : AUDIO_IN) jack(p, audio);
		for (Point p : AUDIO_OUT) jack(p, audio);
		nvgBeginPath(vg);
		nvgCircle(vg, BUTTON.x, BUTTON.y, BUTTON_SIZE / 2);
		nvgFillColor(vg, nvgRGB(0xe4, 0x63, 0x2d));
		nvgFill(vg);

		for (standard::Rect r : {NAME, NOTES}) {
			bool isName = r.y == NAME.y;
			TextBox field;
			field.box.size = math::Vec(r.w, r.h);
			field.multiline = !isName;
			field.fontSize = isName ? NAME_SIZE : NOTES_SIZE;
			field.text = isName ? names[side] : editing ? longNotes : threeLines;
			field.cursor = field.text.size();
			field.selection = editing && !isName ? field.cursor - 30 : field.cursor;
			nvgSave(vg);
			nvgTranslate(vg, r.x, r.y);
			field.drawText(vg, font, editing);

			// Whole characters found by a click on them, wherever they are drawn.
			nvgFontFaceId(vg, font);
			TextLayout shown = field.layOut(vg);
			math::Vec origin = field.origin(shown);
			for (int k = 0; k <= (int) field.text.size(); k++) {
				math::Vec spot(shown.xAt(vg, field.text, k), (shown.rowAt(k) + 0.5f) * shown.size * TextLayout::LINE_HEIGHT);
				CHECK(shown.indexAt(vg, field.text, spot.plus(origin).minus(origin)) == k || k > shown.rows[shown.rowAt(k)].end);
			}
			if (isName) {
				float used = nvgTextBounds(vg, 0, 0, field.text.c_str(), NULL, NULL);
				printf("  %-22s size %.1f, %.1f of %.0f px wide\n", names[side], shown.size, used, r.w - 2 * TextBox::PAD_X);
				CHECK(side == 3 || used <= r.w - 2 * TextBox::PAD_X + 0.1f);
				CHECK(origin.y > 0);
			}
			else if (!editing)
				CHECK(origin.y + shown.height() <= r.h);
			nvgRestore(vg);
		}
		nvgRestore(vg);
	}

	// Beside them, VCV Notes' own font and size, for comparison.
	int notesFont = nvgCreateFont(vg, "notes", "/Applications/VCV Rack 2 Pro.app/Contents/Resources/res/fonts/ShareTechMono-Regular.ttf");
	if (notesFont >= 0) {
		nvgSave(vg);
		nvgTranslate(vg, 4 * (WIDTH + GAP), 0);
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, 240, 150);
		nvgFillColor(vg, nvgRGB(0x12, 0x12, 0x12));
		nvgFill(vg);
		bndSetFont(notesFont);
		bndIconLabelCaret(vg, 5, 20, 230, 120, -1, nvgRGB(0xff, 0xd7, 0x14), 12, "Kick Drum\nTune low\nShort decay\n\nSnap about 3/4, noise at half", nvgRGB(0, 0, 0), 0, -1);
		nvgRestore(vg);
	}

	// ADAT CV 8: working, and with a problem to show.
	namespace ad = adatlayout;
	window::Svg* adatPanel = load("res/AdatCv8.svg");
	CHECK(adatPanel->getSize().x == ad::WIDTH && adatPanel->getSize().y == HEIGHT);
	std::vector<Point> adatJacks;
	for (int i = 0; i < 8; i++) {
		adatJacks.push_back(ad::toJack(i));
		adatJacks.push_back(ad::fromJack(i));
	}
	for (size_t i = 0; i < adatJacks.size(); i++)
		for (size_t k = 0; k < i; k++)
			CHECK(std::hypot(adatJacks[i].x - adatJacks[k].x, adatJacks[i].y - adatJacks[k].y) >= JACK_SIZE);
	for (int side = 0; side < 2; side++) {
		AdatScreen screen;
		screen.driver = "Core Audio";
		screen.device = side ? "An Audio Device With A Very Long Name (12345678)" : "Fireface UCX II (12345678)";
		screen.rate = side ? "96 kHz" : "48 kHz";
		screen.block = "Block 64";
		screen.out = side ? "101–108" : "13–20";
		screen.in = side ? "none" : "13–20";
		screen.status = side ? "Resampling: Rack 48, device 96" : "Rates match, no resampling";
		screen.warning = side;
		nvgSave(vg);
		nvgTranslate(vg, ADAT_X + side * (ad::WIDTH + GAP), 0);
		window::svgDraw(vg, adatPanel->handle);
		for (int i = 0; i < 16; i++) {
			Point p = adatJacks[i];
			nvgSave(vg);
			nvgTranslate(vg, p.x - JACK_SIZE / 2, p.y - JACK_SIZE / 2);
			window::svgDraw(vg, (i % 2 ? audio : sending)->handle);
			nvgRestore(vg);
			// Stand-ins for the lights: red, blue, off, and one clipping.
			auto light = [&](float x, float w, float h, NVGcolor color) {
				nvgBeginPath(vg);
				nvgRoundedRect(vg, x - w / 2, p.y - ad::LABEL_UP - h / 2, w, h, std::min(w, h) / 2);
				nvgFillColor(vg, color);
				nvgFill(vg);
			};
			NVGcolor off = nvgRGB(0x15, 0x12, 0x0f), signal[] = {nvgRGB(0xff, 0x40, 0x38), nvgRGB(0x4a, 0x7d, 0xff), off};
			light(p.x + (i % 2 ? ad::FROM_LIGHT : ad::TO_LIGHT), ad::LIGHT_SIZE, ad::LIGHT_SIZE, signal[i / 2 % 3]);
			if (i % 2 == 0) light(p.x + ad::CLIP, ad::CLIP_WIDTH, ad::CLIP_HEIGHT, i == 6 ? nvgRGB(0xff, 0xc5, 0x31) : off);
		}
		screen.draw(vg, font);
		nvgRestore(vg);
	}
	// Every status line that the module can show fits.
	nvgFontFaceId(vg, font);
	nvgFontSize(vg, ad::STATUS_TEXT * 1.366f);
	for (const char* text : {"Resampling: Rack 176.4, device 176.4", "Another module sends on these channels", "Calibrate TO 8 with a meter first",
			"FROM 8: Not steady, check DC jumper", "FROM 8: 5 V reading is too far off", "FROM 8: No change, check the cable", "Round trip 100.00 ms (19200 samples)"})
		CHECK(nvgTextBounds(vg, 0, 0, text, NULL, NULL) <= ad::WIDTH - 12);

	// Finding a character by its place on screen and back.
	nvgFontFaceId(vg, font);
	std::string text = std::string(longNotes) + "\n";
	TextLayout layout(vg, text, NOTES_SIZE, NOTES.w - 2 * TextBox::PAD_X, true);
	CHECK(layout.rows.size() > 5 && layout.rows.back().start == (int) text.size());
	for (size_t r = 0; r < layout.rows.size(); r++)
		for (int i = layout.rows[r].start; i <= layout.rows[r].end; i++) {
			CHECK(layout.rowAt(i) == (int) r);
			float x = layout.xAt(vg, text, i);
			CHECK(x <= NOTES.w - 2 * TextBox::PAD_X + 0.5f);
			CHECK(layout.indexAt(vg, text, math::Vec(x, (r + 0.5f) * NOTES_SIZE * TextLayout::LINE_HEIGHT)) == i);
		}
	TextLayout empty(vg, "", NOTES_SIZE, 94, true);
	CHECK(empty.rows.size() == 1 && empty.indexAt(vg, "", math::Vec(50, 50)) == 0);

	nvgEndFrame(vg);
	std::vector<unsigned char> pixels(W * H * 4);
	glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	CHECK(glGetError() == GL_NO_ERROR);
	// OpenGL's first row is the bottom one, so write from the last row up.
	CHECK(stbi_write_png(argv[1], W, H, 4, pixels.data() + (H - 1) * W * 4, -W * 4));
	printf("draw: %d checks passed, wrote %s\n", checks, argv[1]);
	fflush(stdout);
	_Exit(0);
}
