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

/** A pad. A click selects it, and plays its take or hits the drum if it is empty. With Shift or Cmd (Ctrl on Windows and Linux) it
chooses takes instead, silently. A drag takes the chosen files to another program, or this one alone.
It is a ParamWidget so that modules such as MIDI-CAT can map a button to it. */
struct TakeArea : app::ParamWidget {
	static constexpr float CLICK_DISTANCE = 4; // the mouse may move this much in a click
	int slot = 0;
	Selection* selection = nullptr;
	/** What the button that is down can still do. */
	bool canPlay = false, canDrag = false;
	math::Vec moved;

	M* getModule() { return static_cast<M*>(module); }
	void play() {
		selection->clear(slot);
		getModule()->clickPad(slot);
	}

	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS || (e.button != GLFW_MOUSE_BUTTON_LEFT && e.button != GLFW_MOUSE_BUTTON_RIGHT)) return;
		e.consume(this);
		M* module = getModule();
		bool right = e.button == GLFW_MOUSE_BUTTON_RIGHT, usable = bool(module->getTake(slot));
		if (!right) ParamWidget::onButton(e); // a plain click picks it for mapping
		bool toggles = !right && (e.mods & RACK_MOD_CTRL);
		canPlay = canDrag = false;
		if (right) addSlotItems(createMenu(), module, slot);
		else if (!usable) {
			if (!toggles && !(e.mods & GLFW_MOD_SHIFT)) module->clickPad(slot);
			return;
		}
		else if (toggles) selection->toggle(slot);
		else if (e.mods & GLFW_MOD_SHIFT) selection->chooseTo(slot);
		// The start of a drag looks the same, so a chosen take waits for the release.
		else if (selection->chosen[slot]) canPlay = true;
		else play();
		// Not the take that this click has just left out.
		canDrag = !right && (!toggles || selection->chosen[slot]);
	}
	/** No tooltip, which would cover the other pads. */
	void onEnter(const EnterEvent& e) override {}
	void onLeave(const LeaveEvent& e) override {}
	void onDragStart(const DragStartEvent& e) override { moved = math::Vec(); }
	void onDragMove(const DragMoveEvent& e) override {
		moved = moved.plus(e.mouseDelta);
		if (!canDrag || moved.norm() < CLICK_DISTANCE) return;
		canPlay = canDrag = false; // only one try for each press
		if (!dragout::isSupported()) return;
		std::vector<std::string> files = getModule()->getFiles(selection->chosen[slot] ? selection->slots() : std::vector<int>{slot});
		if (!files.empty()) dragout::start(files);
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (canPlay) play();
		canPlay = canDrag = false;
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
				const standard::Rect r = slot(i);
				auto* take = createParam<TakeArea>(Vec(r.x, r.y), module, M::PAD_PARAM + i);
				take->box.size = Vec(r.w, r.h);
				take->slot = i;
				take->selection = &display->screen.selection;
				addParam(take);
			}
			addClick(capturelayout::CAPTURE, [=]() { module->pressCapture(); });
			addClick(PLAY, [=]() { module->pressPlayAll(); });
			addClick(CLEAR, [=]() { module->clear(); });
			addClick(SAVE, [=]() { module->save(); });
		}

		name = addArea<TextBox>(NAME);
		name->module = module;
		name->textId = M::NAME_TEXT;
		name->padX = 6;
		name->fontSize = DISPLAY_TEXT;
		name->smallestSize = LABEL_TEXT;
		name->useMono();

		addInput(createInputCentered<TriggerJack>(Vec(TRIG_IN.x, TRIG_IN.y), module, M::TRIG_INPUT));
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
			for (int i = 0; i < SLOTS; i++) {
				capture::TakePtr take = m->getShownTake(i);
				if (s.takes[i] != take) s.selection.drop(i);
				s.takes[i] = take;
			}
			s.selectedPad = m->getSelectedPad();
			s.active = m->activeSlot();
			s.recording = m->isRecording();
			s.replacing = m->isReplacingAll();
			s.newTakes = m->countNewTakes();
			s.playingAll = m->isPlayingAll();
			M::StatusLine status = m->getStatus();
			s.status = status.text;
			s.warns = status.warns;
		}
		ModuleWidget::step();
	}

	/** Space plays the selected pad, unless a text is being edited, which takes the key first. */
	void onHoverKey(const HoverKeyEvent& e) override {
		M* m = static_cast<M*>(module);
		if (m && e.key == GLFW_KEY_SPACE && (e.mods & RACK_MOD_MASK) == 0) {
			if (e.action == GLFW_PRESS) m->clickPad(m->getSelectedPad());
			if (e.action == GLFW_PRESS || e.action == GLFW_REPEAT) e.consume(this);
			return;
		}
		ModuleWidget::onHoverKey(e);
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
