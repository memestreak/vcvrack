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
	const int SCALE = 3, GAP = 20, W = (2 * WIDTH + GAP) * SCALE, H = HEIGHT * SCALE;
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
	int font = nvgCreateFont(vg, "manrope", "res/fonts/Manrope-Regular.ttf");
	CHECK(font >= 0);

	auto load = [](const char* file) {
		auto* svg = new window::Svg;
		svg->loadFile(file);
		return svg;
	};
	window::Svg *panel = load("res/PadStrip.svg"), *trigger = load("res/JackTrigger.svg"), *audio = load("res/JackAudio.svg");
	CHECK(panel->getSize().x == WIDTH && panel->getSize().y == HEIGHT);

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
	for (int side = 0; side < 2; side++) {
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
			field.text = side ? (isName ? "Snare Drum, long name" : longNotes) : (isName ? "Kick Drum" : "Tune low, short decay");
			field.cursor = field.text.size();
			field.selection = side && !isName ? field.cursor - 30 : field.cursor;
			nvgSave(vg);
			nvgTranslate(vg, r.x, r.y);
			field.drawText(vg, font, side);
			nvgRestore(vg);
		}
		nvgRestore(vg);
	}

	// Finding a character by its place on screen and back.
	nvgFontFaceId(vg, font);
	std::string text = std::string(longNotes) + "\n";
	TextLayout layout(vg, text, NOTES_SIZE, NOTES.w - 2 * TextBox::PAD_X, true);
	CHECK(layout.rows.size() > 7 && layout.rows.back().start == (int) text.size());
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
