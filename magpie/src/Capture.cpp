// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include <osdialog.h>
#include "plugin.hpp"
#include "CaptureLayout.hpp"
#include "CaptureModule.hpp"
#include "CaptureScreen.hpp"
#include "DragOut.hpp"
#include "Jack.hpp"
#include "ScreenWidget.hpp"
#include "TextBox.hpp"

using namespace capture;
typedef CaptureModule M;

namespace {

/** A menu may outlive its module, so each action looks the module up again. */
M* findModule(int64_t id) {
	return dynamic_cast<M*>(APP->engine->getModule(id));
}

void chooseFolder(int64_t id) {
	M* m = findModule(id);
	if (!m) return;
	std::string start = system::isDirectory(m->getFolder()) ? m->getFolder() : "";
	char* path = osdialog_file(OSDIALOG_OPEN_DIR, start.empty() ? NULL : start.c_str(), NULL, NULL);
	if (!path) return;
	m = findModule(id);
	if (m) m->setFolder(path);
	std::free(path);
}

void addSlotItems(ui::Menu* menu, M* module, int slot) {
	int64_t id = module->id;
	bool usable = module->getTake(slot) && !module->isRecording();
	menu->addChild(createMenuLabel(string::f("Take %d", slot + 1)));
	menu->addChild(createMenuItem("Play", "", [=]() { if (M* m = findModule(id)) m->playTake(slot); }, !usable));
	menu->addChild(createMenuItem("Record only this take again", "", [=]() { if (M* m = findModule(id)) m->retake(slot); }, !usable));
}

/** A take: a click plays it, and a drag takes its file to another program. */
struct TakeArea : ClickArea {
	static constexpr float CLICK_DISTANCE = 4; // the mouse may move this much in a click
	/** Gets whether Shift is down. */
	std::function<void(bool shift)> drag;
	math::Vec moved;
	bool dragged = false;

	void onDragStart(const DragStartEvent& e) override {
		moved = math::Vec();
		dragged = e.button != GLFW_MOUSE_BUTTON_LEFT;
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (dragged) return;
		moved = moved.plus(e.mouseDelta);
		if (moved.norm() < CLICK_DISTANCE) return;
		dragged = true; // only one try for each press
		drag((APP->window->getMods() & RACK_MOD_MASK) == GLFW_MOD_SHIFT);
	}
};

struct CaptureWidget : app::ModuleWidget {
	ScreenWidget<CaptureScreen>* display;
	TextBox* name;

	template <class T>
	T* addArea(standard::Rect r) {
		T* area = createWidget<T>(Vec(r.x, r.y));
		area->box.size = Vec(r.w, r.h);
		addChild(area);
		return area;
	}
	void addClick(standard::Rect r, std::function<void()> click, int mouseButton = GLFW_MOUSE_BUTTON_LEFT) {
		auto* area = addArea<ClickArea>(r);
		area->click = click;
		area->mouseButton = mouseButton;
	}

	CaptureWidget(M* module) {
		using namespace capturelayout;
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Capture.svg")));
		display = addArea<ScreenWidget<CaptureScreen>>({0, 0, WIDTH, HEIGHT});
		if (module) {
			addClick(FEWER, [=]() { module->setLayers(module->getLayers() - 1); });
			addClick(MORE, [=]() { module->setLayers(module->getLayers() + 1); });
			addClick(VARIATION_MODE, [=]() { module->setMode(M::VARIATION); });
			addClick(VELOCITY_MODE, [=]() { module->setMode(M::VELOCITY); });
			for (int i = 0; i < SLOTS; i++) {
				auto* take = addArea<TakeArea>(slot(i));
				take->click = [=]() { module->playTake(i); };
				take->drag = [=](bool shift) {
					if (!dragout::isSupported()) return;
					std::vector<std::string> files = module->getFiles(i, shift);
					if (!files.empty()) dragout::start(files);
				};
				addClick(slot(i), [=]() { addSlotItems(createMenu(), module, i); }, GLFW_MOUSE_BUTTON_RIGHT);
			}
			addClick(capturelayout::CAPTURE, [=]() { module->pressCapture(); });
			addClick(PLAY_ALL, [=]() { module->pressPlayAll(); });
			addClick(SAVE, [=]() { module->save(); });
		}

		name = addArea<TextBox>(NAME);
		name->module = module;
		name->textId = M::NAME_TEXT;
		name->padX = 6;
		name->fontSize = DISPLAY_TEXT;
		name->smallestSize = LABEL_TEXT;

		addOutput(createOutputCentered<TriggerJack>(Vec(TRIG, JACKS), module, M::TRIG_OUTPUT));
		addOutput(createOutputCentered<VelocityJack>(Vec(VELOCITY, JACKS), module, M::VELOCITY_OUTPUT));
		addInput(createInputCentered<AudioJack>(Vec(IN_LEFT, JACKS), module, M::LEFT_INPUT));
		addInput(createInputCentered<AudioJack>(Vec(IN_RIGHT, JACKS), module, M::RIGHT_INPUT));
		addOutput(createOutputCentered<AudioJack>(Vec(OUT_LEFT, JACKS), module, M::LEFT_OUTPUT));
		addOutput(createOutputCentered<AudioJack>(Vec(OUT_RIGHT, JACKS), module, M::RIGHT_OUTPUT));
		if (!module) display->screen.status = "Records a drum's hits for a sampler";
	}

	void step() override {
		if (M* m = static_cast<M*>(module)) {
			m->update();
			CaptureScreen& s = display->screen;
			s.showsNameHint = name->text.empty() && APP->event->getSelectedWidget() != name;
			s.layers = m->getLayers();
			s.velocityMode = m->getMode() == M::VELOCITY;
			for (int i = 0; i < SLOTS; i++) s.takes[i] = m->getTake(i);
			s.active = m->activeSlot();
			s.recording = m->isRecording();
			s.replacing = m->isReplacingAll();
			s.playingAll = m->isPlayingAll();
			M::StatusLine status = m->getStatus();
			s.status = status.text;
			s.warns = status.warns;
		}
		ModuleWidget::step();
	}

	void appendContextMenu(ui::Menu* menu) override {
		M* m = static_cast<M*>(module);
		int64_t id = m->id;
		/** A submenu with a check mark at the current choice. */
		auto addChoices = [=](const std::string& title, std::vector<float> values, std::function<std::string(float)> name, std::function<float(M*)> get, std::function<void(M*, float)> set) {
			menu->addChild(createSubmenuItem(title, name(get(m)), [=](ui::Menu* menu) {
				for (float value : values)
					menu->addChild(createCheckMenuItem(name(value), "",
						[=]() { M* m = findModule(id); return m && get(m) == value; },
						[=]() { if (M* m = findModule(id)) set(m, value); }));
			}));
		};
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Bring back previous takes", "", [=]() { if (M* m = findModule(id)) m->bringBack(); }, !m->hasPrevious() || m->isRecording()));
		menu->addChild(new ui::MenuSeparator);
		addChoices("Softest velocity", {std::begin(M::SOFTEST_VOLTS), std::end(M::SOFTEST_VOLTS)}, [](float v) { return string::f("%g V", v); },
			[](M* m) { return m->getSoftestVolts(); }, [](M* m, float v) { m->setSoftestVolts(v); });
		addChoices("Silence is below", {std::begin(M::SILENCE_DB), std::end(M::SILENCE_DB)}, [](float v) { return string::f("%g dB", v); },
			[](M* m) { return m->getSilenceDb(); }, [](M* m, float v) { m->setSilenceDb(v); });
		addChoices("Longest take", {std::begin(M::LONGEST_SECONDS), std::end(M::LONGEST_SECONDS)}, [](float v) { return string::f("%g s", v); },
			[](M* m) { return m->getLongestSeconds(); }, [](M* m, float v) { m->setLongestSeconds(v); });
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Saves in " + string::ellipsizePrefix(m->getFolder(), 50)));
		menu->addChild(createMenuItem("Choose another folder…", "", [=]() { chooseFolder(id); }));
		menu->addChild(createMenuItem("Open the folder", "", [=]() {
			if (M* m = findModule(id)) system::openDirectory(m->getFolder());
		}, !system::isDirectory(m->getFolder())));
	}
};

} // namespace

Model* modelCapture = createModel<CaptureModule, CaptureWidget>("Capture");
