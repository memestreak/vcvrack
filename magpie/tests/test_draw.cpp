// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

// Draws the panel with Rack's own SVG and text code in an unseen window, and
// saves PNGs. Usage: test_draw <pads and CV 8.png> <Drum CV.png> <Capture.png>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <nanovg.h>
#define NANOVG_GL2
#include <nanovg_gl.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb_image_write.h>
#include "CaptureLayout.hpp"
#include "CaptureScreen.hpp"
#include "Cv8Layout.hpp"
#include "DrumCvLayout.hpp"
#include "DrumCvPresets.hpp"
#include "DrumCvScreen.hpp"
#include "Cv8Screen.hpp"
#include "Layout.hpp"
#include "ModeSwitch.hpp"
#include "TextBox.hpp"
#include "check.hpp"

using namespace rack;
using namespace standard;
Plugin* pluginInstance = nullptr;

static void beginPicture(NVGcontext* vg, int w, int h, float scale) {
	GLuint fbo, buffers[2];
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glGenRenderbuffers(2, buffers);
	glBindRenderbuffer(GL_RENDERBUFFER, buffers[0]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers[0]);
	glBindRenderbuffer(GL_RENDERBUFFER, buffers[1]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
	CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
	glViewport(0, 0, w, h);
	glClearColor(0.95f, 0.96f, 0.97f, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	nvgBeginFrame(vg, w, h, 1);
	nvgScale(vg, scale, scale);
}

/** Saves a part of the picture, with x and y from its top left. */
static void savePart(int pictureHeight, int x, int y, int w, int h, const char* path) {
	std::vector<unsigned char> pixels(w * h * 4);
	glReadPixels(x, pictureHeight - y - h, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	CHECK(glGetError() == GL_NO_ERROR);
	// OpenGL's first row is the bottom one, so write from the last row up.
	CHECK(stbi_write_png(path, w, h, 4, pixels.data() + (h - 1) * w * 4, -w * 4));
}

static void savePicture(NVGcontext* vg, int w, int h, const char* path) {
	nvgEndFrame(vg);
	savePart(h, 0, 0, w, h, path);
}

/** Rack's own drawing of a part, as its widget shows it, with the light shadow that jacks and screws have. */
struct Part {
	window::Svg svg;
	Part(const std::string& name) {
		svg.loadFile("/Applications/VCV Rack 2 Pro.app/Contents/Resources/res/ComponentLibrary/" + name + ".svg");
		CHECK(svg.handle);
	}
	void draw(NVGcontext* vg, float x, float y, bool shadow = true) {
		math::Vec size = svg.getSize();
		if (shadow) drawing::dot(vg, x, y + 0.1f * size.y, size.x / 2, nvgRGBAf(0, 0, 0, 0.15f));
		nvgSave(vg);
		nvgTranslate(vg, x - size.x / 2, y - size.y / 2);
		window::svgDraw(vg, svg.handle);
		nvgRestore(vg);
	}
};

static void drawScrews(NVGcontext* vg, float width) {
	static Part part("ScrewSilver");
	CHECK(std::round(part.svg.getSize().x) == SCREW && std::round(part.svg.getSize().y) == SCREW);
	for (int i = 0; i < 4; i++) part.draw(vg, screw(i, width).x + SCREW / 2, screw(i, width).y + SCREW / 2);
}

static void drawModeSwitch(NVGcontext* vg, Point middle, bool velocityMode) {
	static Part down("CKSS_0"), up("CKSS_1");
	window::Svg& svg = (velocityMode ? up : down).svg;
	math::Vec upright = svg.getSize();
	nvgSave(vg);
	nvgTranslate(vg, middle.x - upright.y / 2, middle.y - upright.x / 2);
	drawSideways(vg, svg.handle, upright.y);
	nvgRestore(vg);
}

/** The real switch draws what the pictures show, and nothing else, and Rack's square on a
control that is mapped to MIDI. */
static void checkRealModeSwitch(NVGcontext* vg) {
	APP->engine = new engine::Engine;
	auto* module = new engine::Module;
	module->config(1, 0, 0);
	module->configSwitch(0, 0.f, 1.f, 0.f, "Mode", {"Drift", "Velocity"});
	APP->engine->addModule(module);
	engine::ParamHandle handle;
	handle.color = nvgRGB(0xff, 0xff, 0x40);
	APP->engine->addParamHandle(&handle);
	const int SCALE = 8, W = 40 * SCALE, H = 30 * SCALE;
	const Point middle{20, 15};
	auto pixels = [&](std::function<void()> draw, const char* path) {
		beginPicture(vg, W, H, SCALE);
		draw();
		savePicture(vg, W, H, path);
		std::vector<unsigned char> all(W * H * 4);
		glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, all.data());
		return all;
	};
	auto* widget = createParamCentered<ModeSwitch>(Vec(middle.x, middle.y), module, 0);
	CHECK(widget->box.size.x > 20 && widget->box.size.y == 14);
	auto drawWidget = [&]() {
		widget::Widget::DrawArgs args;
		args.vg = vg;
		args.clipBox = math::Rect(Vec(), widget->box.size);
		nvgTranslate(vg, widget->box.pos.x, widget->box.pos.y);
		widget->draw(args);
	};
	for (bool velocity : {false, true}) {
		APP->engine->setParamValue(module, 0, velocity);
		widget->step();
		const auto plain = pixels(drawWidget, velocity ? "build/switch-velocity.png" : "build/switch-drift.png");
		CHECK(plain == pixels([&]() { drawModeSwitch(vg, middle, velocity); }, "build/switch-expected.png"));
		APP->engine->updateParamHandle(&handle, module->id, 0);
		CHECK(plain != pixels(drawWidget, "build/switch-mapped.png"));
		APP->engine->updateParamHandle(&handle, -1, 0);
	}
	delete widget;
}

/** The switch is clear of its badges, and all of it is between `top` and the captions. */
static void checkModeSwitch(Point middle, float top, float captions, float panelWidth) {
	const float SWITCH_WIDTH = 20.64f, SWITCH_HEIGHT = 14;
	CHECK(modeswitch::BADGE_AWAY - modeswitch::BADGE_WIDTH / 2 > SWITCH_WIDTH / 2 + 3);
	CHECK(modeswitch::name(middle, true).y - 7.5f / 2 > top + 2 && modeswitch::NAME_UP - 7.5f / 2 > SWITCH_HEIGHT / 2 + 1);
	CHECK(middle.y + SWITCH_HEIGHT / 2 + 5 < captions - 6.5f / 2);
	for (bool velocity : {false, true}) {
		standard::Rect area = modeswitch::area(middle, velocity);
		CHECK(area.x + area.w <= panelWidth - 5);
		CHECK(velocity ? area.x > middle.x + SWITCH_WIDTH / 2 : area.x + area.w < middle.x - SWITCH_WIDTH / 2);
		CHECK(area.y + area.h < modeswitch::captionArea(middle, captions).y);
	}
}

/** Drum CV with every factory module, one below the other, the Ultra-Perc first,
in DRIFT on the left and VELOCITY on the right. The second row has cables in
some CV inputs. The first row is also saved as
two pictures, for the guide, and the second one's left as a third. */
static void drawDrumCv(NVGcontext* vg, int medium, const char* path) {
	namespace dr = drumcvlayout;
	const int SCALE = 3, W = (2 * dr::WIDTH + 20) * SCALE;
	const float ROW = HEIGHT + 20;
	int bold = nvgCreateFont(vg, "bold", "res/fonts/Manrope-Bold.ttf"), mono = nvgCreateFont(vg, "mono", "res/fonts/SpaceMono-Regular.ttf");
	CHECK(bold >= 0 && mono >= 0);
	window::Svg panel;
	Part jack("PJ301M");
	CHECK(jack.svg.getSize().x <= JACK_SIZE);
	panel.loadFile("res/DrumCv.svg");
	CHECK(panel.getSize().x == dr::WIDTH && panel.getSize().y == HEIGHT);

	// Nothing touches: neighboring rings, even with both dots between them, and what
	// is above and below them.
	const float RING = dr::RING_RADIUS + std::max(dr::RING_WIDTH / 2, dr::RING_DOT_RADIUS);
	CHECK(dr::columnX(1) - dr::columnX(0) > 2 * RING + 1);
	CHECK(dr::KNOBS - RING > dr::TRIGGER_BOX.y + 5 && dr::KNOBS + RING < dr::LABELS - dr::LABEL_TEXT / 2);
	const float JACK_RADIUS = JACK_SIZE / 2;
	CHECK(dr::columnX(1) - dr::columnX(0) > JACK_SIZE);
	CHECK(dr::IN_JACKS + JACK_RADIUS + 5 < dr::OUT_PLATE.y);
	CHECK(dr::NOTE.y + dr::NOTE.h + 5 < dr::PLAY_HEADING - dr::HEADING_TEXT / 2);
	// The velocity jack is above TRIG IN, left of the touch strip, which is level with it and left of the modes.
	const dr::Rect strip = dr::STRENGTH_STRIP;
	CHECK(dr::VELOCITY_IN.x == dr::columnX(0) && dr::VELOCITY_IN.x + JACK_RADIUS + 10 < strip.x);
	CHECK(std::fabs(strip.y + strip.h / 2 - dr::VELOCITY_IN.y) < 0.01f);
	CHECK(strip.y > dr::PLAY_HEADING + dr::HEADING_TEXT / 2 + 5 && strip.y + strip.h + 5 < dr::PLAY_CAPTIONS - dr::CAPTION_TEXT / 2);
	const float jackEnd = dr::VELOCITY_IN.x + JACK_RADIUS, badgeStart = modeswitch::badge(dr::MODE_SWITCH, false).x - modeswitch::BADGE_WIDTH / 2;
	CHECK(std::fabs((strip.x - jackEnd) - (badgeStart - strip.x - strip.w)) < 0.01f);
	CHECK(strip.x + strip.w + 10 < modeswitch::area(dr::MODE_SWITCH, false).x);
	checkModeSwitch(dr::MODE_SWITCH, dr::PLAY_HEADING + dr::HEADING_TEXT / 2, dr::PLAY_CAPTIONS, dr::WIDTH);
	// Between a knob and its jack is the name, with room for a line above and below it, and the ring doesn't take its clicks.
	const dr::Rect name = dr::labelBox(1);
	CHECK(name.y >= dr::KNOBS + dr::COLUMN_WIDTH / 2 && name.y + name.h < dr::IN_JACKS - JACK_RADIUS);
	CHECK(dr::KNOB_NUMBERS - dr::LABEL_TEXT / 2 > dr::SOUND_HEADING + dr::HEADING_TEXT / 2 + 5);
	CHECK(dr::KNOB_NUMBERS + dr::LABEL_TEXT / 2 < dr::KNOBS - RING);
	CHECK(dr::JOIN_GAP > dr::LABEL_TEXT / 2 && dr::KNOBS + dr::KNOB_RADIUS + 5 < dr::LABELS - dr::JOIN_GAP);
	CHECK(dr::LABELS + dr::JOIN_GAP + 5 < dr::IN_JACKS - JACK_RADIUS);
	// The outputs' heading, jacks and labels, from top to bottom.
	CHECK(dr::OUT_HEADING + dr::HEADING_TEXT / 2 < dr::OUT_JACKS - JACK_RADIUS);
	CHECK(dr::TRIG_OUT_LABEL + dr::LABEL_TEXT / 2 < dr::OUT_JACKS - JACK_RADIUS);
	CHECK(dr::OUT_JACKS + JACK_RADIUS < dr::OUT_LABELS - dr::LABEL_TEXT / 2);
	CHECK(dr::OUT_LABELS + dr::LABEL_TEXT / 2 < dr::OUT_PLATE.y + dr::OUT_PLATE.h);
	// The plates are behind the outputs, level with each other, and clear of the inputs.
	CHECK(dr::OUT_PLATE.x + 5 < dr::columnX(1) - JACK_RADIUS);

	CHECK(dr::DISPLAY_CAPTIONS - dr::CAPTION_TEXT / 2 > SCREW && dr::OUT_PLATE.y + dr::OUT_PLATE.h < HEIGHT - SCREW);

	// The trigger's box is around its button and jacks, and clear of the plate, the rings and the heading.
	const float boxEnd = dr::TRIGGER_BOX.x + dr::TRIGGER_BOX.w;
	const float around = std::max(JACK_RADIUS, dr::KNOB_RADIUS) + dr::TRIGGER_BOX_LINE + 2;
	CHECK(dr::TRIGGER_BOX.x + around < dr::columnX(0) && dr::columnX(0) + around < boxEnd);
	CHECK(boxEnd + 5 < dr::OUT_PLATE.x && boxEnd + 5 < dr::columnX(1) - RING);
	CHECK(dr::SOUND_HEADING + dr::HEADING_TEXT / 2 < dr::TRIGGER_BOX.y && dr::TRIGGER_BOX.y + 5 < dr::KNOBS - dr::KNOB_RADIUS);
	CHECK(dr::TRIGGER_BOX.y + dr::TRIGGER_BOX.h == dr::OUT_PLATE.y + dr::OUT_PLATE.h);
	CHECK(dr::TRIGGER_OUT_PLATE.y == dr::OUT_PLATE.y && dr::TRIGGER_OUT_PLATE.y < dr::TRIG_OUT_LABEL - dr::LABEL_TEXT / 2);

	std::vector<drumcv::ModulePreset> modules = drumcv::Library::load().modules;
	CHECK(modules.size() == 11);
	auto first = std::find_if(modules.begin(), modules.end(), [](const drumcv::ModulePreset& m) { return m.name == "SSF Entity Ultra-Perc"; });
	CHECK(first != modules.end());
	std::rotate(modules.begin(), first, first + 1);

	int H = ROW * modules.size() * SCALE;
	beginPicture(vg, W, H, SCALE);
	for (size_t i = 0; i < 2 * modules.size(); i++) {
		const drumcv::ModulePreset& preset = modules[i / 2];
		const drumcv::SoundPreset& sound = preset.sounds.front();
		DrumCvScreen screen;
		screen.module = preset.name;
		screen.sound = sound.name;
		screen.columns = preset.columns;
		screen.settings = sound.settings;
		screen.velocityMode = i % 2;
		screen.showsNoteHint = i / 2 == 2; // the third row, without a note
		if (i / 2 == 1) {
			screen.patched[0] = screen.patched[1] = screen.patched[3] = screen.patched[5] = true;
			screen.cvAmounts[1] = 0.5f;
			screen.cvAmounts[3] = -0.35f;
			screen.cvAmounts[5] = 1;
		}

		nvgSave(vg);
		nvgTranslate(vg, i % 2 * (dr::WIDTH + 20), i / 2 * ROW);
		window::svgDraw(vg, panel.handle);
		screen.drawBody(vg);
		drawScrews(vg, dr::WIDTH);
		for (int c = 0; c <= drumcv::COLUMNS; c++) {
			jack.draw(vg, dr::columnX(c), dr::IN_JACKS);
			jack.draw(vg, dr::columnX(c), dr::OUT_JACKS);
		}
		jack.draw(vg, dr::VELOCITY_IN.x, dr::VELOCITY_IN.y);
		drawModeSwitch(vg, dr::MODE_SWITCH, screen.velocityMode);
		drawing::roundButton(vg, dr::columnX(0), dr::KNOBS, dr::KNOB_RADIUS, drawing::ORANGE);
		screen.drawShade(vg);
		screen.drawLit(vg, {medium, bold, mono});

		auto drawText = [&](TextBox& box, int font, dr::Rect r, const std::string& text, float smallest) {
			box.box.size = math::Vec(r.w, r.h);
			box.text = text;
			nvgSave(vg);
			nvgTranslate(vg, r.x, r.y);
			box.drawText(vg, font, false);
			nvgFontFaceId(vg, font);
			TextLayout shown = box.layOut(vg);
			printf("  %-10s size %.2f, %.1f of %.0f px wide\n", text.c_str(), shown.size, shown.width, r.w - 2 * box.padX);
			CHECK(shown.width <= r.w - 2 * box.padX + 0.5f && shown.size >= smallest);
			nvgRestore(vg);
		};
		for (int c = 0; c < drumcv::COLUMNS; c++) {
			TextBox label;
			label.setUpLabel(c, drumcv::LABEL_LENGTH);
			label.color.a = preset.columns[c].used ? 1.f : DrumCvScreen::FAINT;
			drawText(label, medium, dr::labelBox(c + 1), preset.columns[c].label, dr::CAPTION_TEXT);
		}
		TextBox note;
		note.padX = dr::NOTE_PAD;
		note.fontSize = dr::DISPLAY_TEXT;
		note.smallestSize = dr::LABEL_TEXT;
		note.useMono();
		const float FULL_SIZE = note.fontSize;
		drawText(note, mono, dr::NOTE, i / 2 == 2 ? "" : sound.note, FULL_SIZE);
		for (const drumcv::SoundPreset& other : preset.sounds) {
			note.text = other.note;
			nvgFontFaceId(vg, mono);
			TextLayout shown = note.layOut(vg);
			CHECK(shown.width <= dr::NOTE.w - 2 * note.padX + 0.5f && shown.size >= FULL_SIZE);
		}

		// Names fit, and so does the widest label a person can type.
		auto width = [&](const std::string& text, float size) {
			nvgFontSize(vg, size * TextLayout::NANOVG_SIZE);
			return nvgTextBounds(vg, 0, 0, text.c_str(), NULL, NULL);
		};
		nvgFontFaceId(vg, mono);
		const float NAMES = dr::DISPLAY_TEXT * drawing::MONO_SCALE;
		CHECK(width(preset.name, NAMES) <= dr::MODULE.w - 24);
		for (const drumcv::SoundPreset& any : preset.sounds) CHECK(width(any.name, NAMES) <= dr::SOUND.w - 24);
		nvgFontFaceId(vg, medium);
		CHECK(width("WWWWWWWW", 4.5f) <= dr::COLUMN_WIDTH - 2);
		nvgRestore(vg);
	}
	savePicture(vg, W, H, path);
	for (int mode = 0; mode < 2; mode++)
		savePart(H, mode * (dr::WIDTH + 20) * SCALE, 0, dr::WIDTH * SCALE, HEIGHT * SCALE,
			mode ? "build/drum-cv-velocity.png" : "build/drum-cv-variation.png");
	savePart(H, 0, ROW * SCALE, dr::WIDTH * SCALE, HEIGHT * SCALE, "build/drum-cv-inputs.png");
	savePart(H, 0, 2 * ROW * SCALE, dr::WIDTH * SCALE, HEIGHT * SCALE, "build/drum-cv-no-note.png");
}

/** Capture with takes to save, while recording by velocity, while playing, as it
opens, and with velocity takes to save. The first is also saved alone, for the guide,
and the last, for the readme. */
static void drawCapture(NVGcontext* vg, int medium, const char* path) {
	namespace cl = capturelayout;
	const int SCALE = 3, GAP = 20, SIDES = 5, W = (SIDES * cl::WIDTH + (SIDES - 1) * GAP) * SCALE, H = HEIGHT * SCALE;
	int bold = nvgFindFont(vg, "bold"), mono = nvgFindFont(vg, "mono");
	CHECK(bold >= 0 && mono >= 0);
	window::Svg panel;
	Part jack("PJ301M");
	panel.loadFile("res/Capture.svg");
	CHECK(panel.getSize().x == cl::WIDTH && panel.getSize().y == HEIGHT);
	const float jacks[] = {cl::OUT_LEFT, cl::OUT_RIGHT, cl::TRIG, cl::VELOCITY, cl::IN_LEFT, cl::IN_RIGHT};
	for (int i = 1; i < 6; i++) CHECK(jacks[i] - jacks[i - 1] >= JACK_SIZE);
	// The four keys match, and only outputs are on a plate.
	for (const standard::Rect& key : {cl::PLAY, cl::CLEAR, cl::SAVE}) CHECK(key.w == cl::CAPTURE.w);
	CHECK(cl::SAVE.x + cl::SAVE.w == cl::NAME.x + cl::NAME.w);
	const standard::Rect audioOut = cl::AUDIO_OUT_PLATE, toDrum = cl::TO_DRUM_PLATE;
	auto fits = [](const standard::Rect& plate, float left, float right) { return left - JACK_SIZE / 2 > plate.x && right + JACK_SIZE / 2 < plate.x + plate.w; };
	CHECK(fits(audioOut, cl::OUT_LEFT, cl::OUT_RIGHT) && fits(toDrum, cl::TRIG, cl::VELOCITY));
	CHECK(audioOut.x + audioOut.w < toDrum.x && toDrum.x + toDrum.w < cl::IN_LEFT - JACK_SIZE / 2);
	checkModeSwitch(cl::MODE_SWITCH, cl::NAME.y + cl::NAME.h, cl::SETTING_CAPTIONS, cl::WIDTH);
	CHECK(cl::NAME.y > SCREW && cl::AUDIO_OUT_PLATE.y + cl::AUDIO_OUT_PLATE.h < HEIGHT - SCREW);
	CHECK(cl::NAME.y == drumcvlayout::MODULE.y && cl::JACKS == drumcvlayout::OUT_JACKS);
	CHECK(cl::TRIG_IN.y - JACK_SIZE / 2 > cl::CAPTURE.y + cl::CAPTURE.h + 5 && cl::TRIG_IN.y + JACK_SIZE / 2 < cl::AUDIO_OUT_PLATE.y - 5);

	auto drum = [](float volts, float decay) {
		auto take = std::make_shared<capture::Take>();
		for (int i = 0; i < 12000; i++) take->samples.push_back(volts * std::exp(-i / decay) * std::sin(i * 0.05f + 20 * std::exp(-i / 800.f)));
		take->measure();
		return take;
	};
	beginPicture(vg, W, H, SCALE);
	for (int side = 0; side < SIDES; side++) {
		CaptureScreen screen;
		const bool velocity = side == 1 || side == 4, opened = side == 3;
		screen.layers = velocity ? 8 : 4;
		screen.velocityMode = velocity;
		if (!opened)
			for (int i = 0; i < screen.layers; i++) screen.takes[i] = drum(velocity ? capture::velocityOf(i, 8, 0.1f) : 8 - i % 3, 3000 + 400 * (i * 7 % 4));
		screen.recording = screen.replacing = side == 1;
		screen.newTakes = side == 1 ? 2 : 0;
		screen.playingAll = side == 2;
		screen.selectedPad = side == 4 ? 7 : side;
		screen.active = side == 1 ? 2 : side == 2 ? 1 : -1;
		screen.showsNameHint = opened;
		if (side == 2) screen.selection.chooseTo(1), screen.selection.chooseTo(2);

		nvgSave(vg);
		nvgTranslate(vg, side * (cl::WIDTH + GAP), 0);
		window::svgDraw(vg, panel.handle);
		screen.drawBody(vg);
		drawScrews(vg, cl::WIDTH);
		for (float x : jacks) jack.draw(vg, x, cl::JACKS);
		drawModeSwitch(vg, cl::MODE_SWITCH, screen.velocityMode);
		jack.draw(vg, cl::TRIG_IN.x, cl::TRIG_IN.y);
		screen.drawLit(vg, {medium, bold, mono});
		TextBox name;
		name.box.size = math::Vec(cl::NAME.w, cl::NAME.h);
		name.padX = 6;
		name.fontSize = cl::DISPLAY_TEXT;
		name.smallestSize = cl::LABEL_TEXT;
		name.useMono();
		if (!opened) name.text = "Ultra-Perc Snare";
		nvgTranslate(vg, cl::NAME.x, cl::NAME.y);
		name.drawText(vg, mono, false);
		nvgRestore(vg);
	}
	savePicture(vg, W, H, path);
	savePart(H, 0, 0, cl::WIDTH * SCALE, HEIGHT * SCALE, "build/capture-guide.png");
	savePart(H, 4 * (cl::WIDTH + GAP) * SCALE, 0, cl::WIDTH * SCALE, HEIGHT * SCALE, "build/capture-velocity.png");
}

int main(int argc, char** argv) {
	CHECK(argc == 4);
	CHECK(glfwInit());
	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
	const int SCALE = 3, GAP = 20, CV8_X = 6 * WIDTH + 5 * GAP, W = (CV8_X + 2 * cv8layout::WIDTH + GAP) * SCALE, H = HEIGHT * SCALE;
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
	pluginInstance = new Plugin;
	pluginInstance->path = ".";
	asset::userDir = "build/no-user-folder"; // only the factory's presets
	asset::systemDir = "/Applications/VCV Rack 2 Pro.app/Contents/Resources";
	checkRealModeSwitch(vg);

	auto load = [](const char* file) {
		auto* svg = new window::Svg;
		svg->loadFile(file);
		return svg;
	};
	window::Svg *panel = load("res/PadStrip.svg");
	Part jack("PJ301M");
	CHECK(NAME.y > SCREW && AUDIO_PLATE.y + AUDIO_PLATE.h < HEIGHT - SCREW);
	CHECK(panel->getSize().x == WIDTH && panel->getSize().y == HEIGHT);

	std::vector<Point> round = {TRIG_IN, BUTTON, VELOCITY_IN};
	for (Point p : TRIG_OUT) round.push_back(p);
	for (Point p : VELOCITY_OUT) round.push_back(p);
	for (Point p : AUDIO_IN) round.push_back(p);
	for (Point p : AUDIO_OUT) round.push_back(p);
	for (size_t i = 0; i < round.size(); i++)
		for (size_t k = 0; k < i; k++)
			CHECK(std::hypot(round[i].x - round[k].x, round[i].y - round[k].y) >= JACK_SIZE);

	beginPicture(vg, W, H, SCALE);

	const char* longNotes = "Tune low, short decay.\n\nThe second layer is the click. Keep it quiet, and check it "
		"against the closed hat.\nTry the noise at half, then bring up the snap until it cuts through the mix.";
	const char* names[] = {"Kick Drum", "Side Stick 2", "Crash Cymbal", "Snare Drum, long name"};
	const char* threeLines = "Tune low\nShort decay\nSnap about 3/4";
	for (int side = 0; side < 4; side++) {
		bool editing = side == 3;
		nvgSave(vg);
		nvgTranslate(vg, side * (WIDTH + GAP), 0);
		window::svgDraw(vg, panel->handle);
		drawScrews(vg, WIDTH);
		for (Point p : round)
			if (p.x != BUTTON.x || p.y != BUTTON.y) jack.draw(vg, p.x, p.y);
		drawing::roundButton(vg, BUTTON.x, BUTTON.y, BUTTON_SIZE / 2, drawing::ORANGE);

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

	// CV 8: working, and with a problem to show.
	namespace ad = cv8layout;
	window::Svg* cv8Panel = load("res/Cv8.svg");
	CHECK(cv8Panel->getSize().x == ad::WIDTH && cv8Panel->getSize().y == HEIGHT);
	CHECK(ad::AUDIO.y > SCREW && ad::LEGEND + 4 < HEIGHT - SCREW);
	std::vector<Point> cv8Jacks;
	for (int i = 0; i < 8; i++) {
		cv8Jacks.push_back(ad::toJack(i));
		cv8Jacks.push_back(ad::fromJack(i));
	}
	for (size_t i = 0; i < cv8Jacks.size(); i++)
		for (size_t k = 0; k < i; k++)
			CHECK(std::hypot(cv8Jacks[i].x - cv8Jacks[k].x, cv8Jacks[i].y - cv8Jacks[k].y) >= JACK_SIZE);
	for (int side = 0; side < 2; side++) {
		Cv8Screen screen;
		screen.driver = "Core Audio";
		screen.device = side ? "An Audio Device With A Very Long Name (12345678)" : "Fireface UCX II (12345678)";
		screen.rate = side ? "96 kHz" : "48 kHz";
		screen.block = "Block 64";
		screen.out = side ? "101–108" : "13–20";
		screen.in = side ? "none" : "13–20";
		screen.status = side ? "Resampling: Rack 48, device 96" : "Rates match, no resampling";
		screen.warning = side;
		nvgSave(vg);
		nvgTranslate(vg, CV8_X + side * (ad::WIDTH + GAP), 0);
		window::svgDraw(vg, cv8Panel->handle);
		drawScrews(vg, ad::WIDTH);
		for (int i = 0; i < 16; i++) {
			Point p = cv8Jacks[i];
			jack.draw(vg, p.x, p.y);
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

	savePicture(vg, W, H, argv[1]);
	savePart(H, 0, 0, WIDTH * SCALE, HEIGHT * SCALE, "build/pad-strip.png");
	savePart(H, CV8_X * SCALE, 0, ad::WIDTH * SCALE, HEIGHT * SCALE, "build/cv-8.png");

	drawDrumCv(vg, font, argv[2]);
	drawCapture(vg, font, argv[3]);
	printf("draw: %d checks passed, wrote %s, %s and %s\n", checks, argv[1], argv[2], argv[3]);
	fflush(stdout);
	_Exit(0);
}
