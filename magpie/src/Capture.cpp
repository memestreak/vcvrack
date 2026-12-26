// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include <osdialog.h>
#include "plugin.hpp"
#include "CaptureLayout.hpp"
#include "CaptureModule.hpp"
#include "CaptureScreen.hpp"
#include "DragOut.hpp"
#include "ModeSwitch.hpp"
#include "Screws.hpp"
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

/** A pad. A click selects it, and plays its take, or hits the drum if there are no takes. With Shift or Cmd (Ctrl on Windows and Linux) it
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
	static constexpr double WARNING_SECONDS = 8.0;
	ScreenWidget<CaptureScreen>* display;
	TextBox* name;
	/** CAPTURE, PLAY, CLEAR and SAVE. */
	std::vector<widget::Widget*> keys;
	/** Says what the module is doing or did last. */
	ui::Tooltip* tip = nullptr;
	std::string lastStatus;
	double warningEnd = 0;
	/** Delete is down, and removed takes when it was pressed. */
	bool deletingTakes = false;

	~CaptureWidget() { hideTip(); }

	void hideTip() {
		if (!tip) return;
		APP->scene->removeChild(tip);
		delete tip;
		tip = nullptr;
	}
	/** Shows the status below the keys while the mouse is on one of them. A new warning
	also shows for a while by itself, so that a failure is never silent. */
	void updateTip(const CaptureModule::StatusLine& status) {
		if (status.text != lastStatus) {
			lastStatus = status.text;
			warningEnd = status.warns ? system::getTime() + WARNING_SECONDS : 0;
		}
		bool onKey = std::find(keys.begin(), keys.end(), APP->event->getHoveredWidget()) != keys.end();
		if (!(onKey && settings::tooltips) && system::getTime() >= warningEnd) {
			hideTip();
			return;
		}
		if (!tip) {
			tip = new ui::Tooltip;
			APP->scene->addChild(tip);
		}
		tip->text = status.text;
		const standard::Rect first = capturelayout::CAPTURE;
		tip->box.pos = getAbsoluteOffset(Vec(first.x, first.y + first.h + 2)).round();
	}

	template <class T>
	T* addArea(standard::Rect r) {
		T* area = createWidget<T>(Vec(r.x, r.y));
		area->box.size = Vec(r.w, r.h);
		addChild(area);
		return area;
	}
	ClickArea* addClick(standard::Rect r, std::function<void()> click) {
		auto* area = addArea<ClickArea>(r);
		area->click = click;
		return area;
	}

	CaptureWidget(M* module) {
		using namespace capturelayout;
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Capture.svg")));
		addScrews(this);
		display = addArea<ScreenWidget<CaptureScreen>>({0, 0, WIDTH, HEIGHT});
		if (module) {
			addClick(FEWER, [=]() { module->setLayers(module->getLayers() - 1); });
			addClick(MORE, [=]() { module->setLayers(module->getLayers() + 1); });
			for (M::Mode mode : {M::VARIATION, M::VELOCITY})
				addClick(modeswitch::area(MODE_SWITCH, mode == M::VELOCITY), [=]() { module->setMode(mode); });
			for (int i = 0; i < SLOTS; i++) {
				const standard::Rect r = slot(i);
				auto* take = createParam<TakeArea>(Vec(r.x, r.y), module, M::PAD_PARAM + i);
				take->box.size = Vec(r.w, r.h);
				take->slot = i;
				take->selection = &display->screen.selection;
				addParam(take);
			}
			keys = {
				addClick(capturelayout::CAPTURE, [=]() { module->pressCapture(); }),
				addClick(PLAY, [=]() { module->pressPlayAll(); }),
				addClick(CLEAR, [=]() { module->clear(); }),
				addClick(SAVE, [=]() { module->save(); }),
			};
		}

		auto* modeSwitch = createParamCentered<ModeSwitch>(Vec(MODE_SWITCH.x, MODE_SWITCH.y), module, M::MODE_PARAM);
		if (module) modeSwitch->toggle = [=]() { module->setMode(module->getMode() == M::VELOCITY ? M::VARIATION : M::VELOCITY); };
		addParam(modeSwitch);

		name = addArea<TextBox>(NAME);
		name->module = module;
		name->textId = M::NAME_TEXT;
		name->padX = 6;
		name->fontSize = DISPLAY_TEXT;
		name->smallestSize = LABEL_TEXT;
		name->useMono();

		addInput(createInputCentered<PJ301MPort>(Vec(TRIG_IN.x, TRIG_IN.y), module, M::TRIG_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(TRIG, JACKS), module, M::TRIG_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(VELOCITY, JACKS), module, M::VELOCITY_OUTPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(IN_LEFT, JACKS), module, M::LEFT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(IN_RIGHT, JACKS), module, M::RIGHT_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_LEFT, JACKS), module, M::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_RIGHT, JACKS), module, M::RIGHT_OUTPUT));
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
			updateTip(m->getStatus());
		}
		ModuleWidget::step();
	}

	/** The takes that Delete removes: the chosen ones, or else the selected pad's. */
	std::vector<int> slotsToDelete() {
		M* m = static_cast<M*>(module);
		std::vector<int> slots = display->screen.selection.slots();
		if (slots.empty() && m->getTake(m->getSelectedPad())) slots.push_back(m->getSelectedPad());
		return slots;
	}
	/** Removes takes, if there are any to remove. Returns false if the key is for Rack,
	which deletes the module. */
	bool handleDelete(int action) {
		if (action == GLFW_PRESS) {
			const std::vector<int> slots = slotsToDelete();
			deletingTakes = !slots.empty();
			if (deletingTakes) static_cast<M*>(module)->removeTakes(slots);
		}
		// Rack also deletes the module when the key repeats, so holding it down must not get there.
		return deletingTakes && action != GLFW_RELEASE;
	}

	/** Space plays the selected pad, and Delete removes takes, unless a text is being edited,
	which takes the keys first. */
	void onHoverKey(const HoverKeyEvent& e) override {
		M* m = static_cast<M*>(module);
		if (m && e.key == GLFW_KEY_SPACE && (e.mods & RACK_MOD_MASK) == 0) {
			if (e.action == GLFW_PRESS) m->clickPad(m->getSelectedPad());
			if (e.action == GLFW_PRESS || e.action == GLFW_REPEAT) e.consume(this);
			return;
		}
		// The Delete key of a Mac is Backspace.
		if (m && (e.key == GLFW_KEY_DELETE || e.key == GLFW_KEY_BACKSPACE) && (e.mods & RACK_MOD_MASK) == 0 && handleDelete(e.action)) {
			e.consume(this);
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
		menu->addChild(createMenuLabel(m->getStatus().text));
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
