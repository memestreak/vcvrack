// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "plugin.hpp"
#include "Cv8Core.hpp"
#include "DrumCvLayout.hpp"
#include "DrumCvModule.hpp"
#include "DrumCvScreen.hpp"
#include "HitButton.hpp"
#include "ModeSwitch.hpp"
#include "Screws.hpp"
#include "ScreenWidget.hpp"
#include "TextBox.hpp"

using namespace drumcv;
typedef DrumCvModule M;

namespace {

/** A menu may outlive its module, so each action looks the module up again. */
M* findModule(int64_t id) {
	return dynamic_cast<M*>(APP->engine->getModule(id));
}

////////////////////
// Menus with something to type
////////////////////

/** A menu that stays open until what was typed is accepted. */
struct TypingMenu : ui::Menu {
	struct Field : SelectAllField {
		std::function<void()> enter;
		void onSelectKey(const SelectKeyEvent& e) override {
			if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
				enter();
				e.consume(this);
				return;
			}
			TextField::onSelectKey(e);
		}
	};
	struct Button : ui::MenuItem {
		std::function<void()> press;
		void onAction(const ActionEvent& e) override {
			press();
			e.unconsume(); // stay open, unless accept() closes the menu
		}
	};

	int64_t moduleId = -1;
	Button* button = nullptr;
	ui::MenuLabel* message = nullptr;

	virtual void accept() = 0;

	Field* addField(const std::string& label, const std::string& text) {
		addChild(createMenuLabel(label));
		auto* field = new Field;
		field->box.size.x = 240;
		field->setText(text);
		field->selectAll();
		field->enter = [=]() { accept(); };
		addChild(field);
		return field;
	}
	void addButton(const std::string& text) {
		button = createMenuItem<Button>(text);
		button->press = [=]() { accept(); };
		addChild(button);
		message = createMenuLabel("");
		addChild(message);
	}
	void close() {
		if (auto* overlay = getAncestorOfType<ui::MenuOverlay>()) overlay->requestDelete();
	}
};

struct RangeMenu : TypingMenu {
	int column = 0;
	Field *low = nullptr, *high = nullptr;

	void build(M* module, int column) {
		moduleId = module->id;
		this->column = column;
		const Column& c = module->getColumn(column);
		low = addField("Lowest voltage", string::f("%g", c.range.low));
		high = addField("Highest voltage", string::f("%g", c.range.high));
		low->nextField = low->prevField = high;
		high->nextField = high->prevField = low;
		addButton("Set range");
		APP->event->setSelectedWidget(low);
	}
	void accept() override {
		M* m = findModule(moduleId);
		float from, to;
		if (!m) close();
		else if (!cv8::parseVolts(low->text, from) || !cv8::parseVolts(high->text, to))
			message->text = "Type two voltages, such as -5 and 5";
		else if (!Range(from, to).isValid())
			message->text = "Lowest first, both from -10 to 10 V";
		else {
			m->setRange(column, Range(from, to));
			close();
		}
	}
};

const char* const CANT_WRITE = "Couldn't write to Rack's user folder";

/** Adds a preset. The first press on a name that is taken only warns, and the second
replaces the preset. A new module never replaces one. */
struct SaveMenu : TypingMenu {
	enum Kind { NEW_MODULE, MODULE_COPY, SOUND };
	Kind kind = SOUND;
	Field* name = nullptr;
	std::string warnedAbout;

	void build(M* module, Kind kind, const std::string& suggestion = "") {
		moduleId = module->id;
		this->kind = kind;
		name = addField(kind == NEW_MODULE ? "Name of the new module"
			: kind == MODULE_COPY ? "Save labels, ranges and used columns as" : "Save the knobs, rings and note as", suggestion);
		addButton(verb());
		APP->event->setSelectedWidget(name);
	}
	const char* verb() const { return kind == NEW_MODULE ? "Add" : "Save"; }
	void step() override {
		button->text = !warnedAbout.empty() && string::trim(name->text) == warnedAbout ? "Replace" : verb();
		TypingMenu::step();
	}
	void accept() override {
		M* m = findModule(moduleId);
		if (!m) {
			close();
			return;
		}
		std::string typed = string::trim(name->text);
		bool replace = !typed.empty() && typed == warnedAbout;
		SaveResult result = kind == NEW_MODULE ? saveModule(typed, defaultColumns(), false)
			: kind == MODULE_COPY ? saveModule(typed, m->getProgram().columns, replace) : saveSound(typed, m->getProgram(), replace);
		switch (result) {
			case SaveResult::SAVED:
				if (kind == NEW_MODULE) {
					const Library library = Library::load();
					if (const ModulePreset* added = library.findModule(typed)) m->loadModule(*added);
				}
				else if (kind == MODULE_COPY) m->setPresetNames(typed, typed == m->moduleName() ? m->soundName() : "", false);
				else m->setPresetNames(m->moduleName(), typed, m->getProgram().ownLabels);
				close();
				break;
			case SaveResult::EXISTS:
				if (kind == NEW_MODULE) {
					message->text = "You have a module with this name. Pick another";
					break;
				}
				warnedAbout = typed;
				message->text = "You have one with this name. Replace it?";
				break;
			case SaveResult::IS_FACTORY: message->text = "A factory preset has this name. Pick another"; break;
			case SaveResult::NO_NAME: message->text = "Type a name"; break;
			case SaveResult::FAILED: message->text = CANT_WRITE; break;
		}
	}
};

////////////////////
// Other menus
////////////////////

/** Lists the factory's presets, then the user's own. */
template <class Preset>
void addPresetItems(ui::Menu* menu, const std::vector<Preset>& presets, const std::string& current, std::function<void(const Preset&)> load) {
	for (bool factory : {true, false}) {
		bool any = false;
		for (const Preset& preset : presets) {
			if (preset.factory != factory) continue;
			if (!any) menu->addChild(createMenuLabel(factory ? "Factory" : "Yours"));
			any = true;
			menu->addChild(createMenuItem(preset.name, CHECKMARK(preset.name == current), [=]() { load(preset); }));
		}
	}
}

void addSaveItem(ui::Menu* menu, M* module, const std::string& text, SaveMenu::Kind kind, const std::string& suggestion = "") {
	int64_t id = module->id;
	menu->addChild(createMenuItem(text, "", [=]() {
		if (M* m = findModule(id)) createMenu<SaveMenu>()->build(m, kind, suggestion);
	}));
}

/** Changes a preset file. The menu closes once that worked. Until then the item says
what is wrong. */
struct FileItem : ui::MenuItem {
	/** If there is one, the first click only asks this. */
	std::string question;
	std::function<SaveResult()> change;
	bool asked = false;

	void onAction(const ActionEvent& e) override {
		if (!question.empty() && !asked) {
			asked = true;
			text = question;
			e.unconsume();
		}
		else if (change() == SaveResult::FAILED) {
			text = std::string(CANT_WRITE) + ". Click to try again";
			e.unconsume();
		}
		else e.consume(this);
	}
};

void addFileItem(ui::Menu* menu, const std::string& text, const std::string& question, std::function<SaveResult()> change) {
	auto* item = createMenuItem<FileItem>(text);
	item->question = question;
	item->change = change;
	menu->addChild(item);
}

void addProblems(ui::Menu* menu, const Library& library) {
	if (library.problems.empty()) return;
	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuLabel("Presets that can't be used"));
	for (const std::string& problem : library.problems) menu->addChild(createMenuLabel(problem));
}

/** Before a menu reads the files, in case a text is still being edited. */
void saveTexts(M* module) {
	module->saveLabels();
	module->saveNote();
}

void addModuleItems(ui::Menu* menu, M* module) {
	int64_t id = module->id;
	saveTexts(module);
	Library library = Library::load();
	addPresetItems<ModulePreset>(menu, library.modules, module->moduleName(), [=](const ModulePreset& preset) {
		if (M* m = findModule(id)) m->loadModule(preset);
	});
	const std::string name = module->moduleName();
	const ModulePreset* chosen = library.findModule(name);
	menu->addChild(new ui::MenuSeparator);
	addSaveItem(menu, module, "Add a module…", SaveMenu::NEW_MODULE);
	addSaveItem(menu, module, "Save a copy of this module…", SaveMenu::MODULE_COPY, chosen && chosen->factory ? "" : name);
	if (chosen && !chosen->factory) {
		const int sounds = chosen->sounds.size();
		const std::string with = sounds == 0 ? "" : sounds == 1 ? " and its sound" : string::f(" and its %d sounds", sounds);
		addFileItem(menu, "Delete " + name + "…", "Delete " + name + with + "? Click again", [=]() {
			SaveResult result = deleteModule(name);
			M* m = findModule(id);
			if (m && result == SaveResult::SAVED) m->setPresetNames("", "", true);
			return result;
		});
	}
	if (chosen && chosen->factory) {
		const ModulePreset preset = *chosen;
		menu->addChild(createMenuItem("Restore built-in names", "", [=]() { if (M* m = findModule(id)) m->restoreLabels(preset); },
			labelsOf(module->getProgram().columns) == preset.factoryLabels));
	}
	menu->addChild(createMenuItem("Open the folder with yours", "", []() {
		system::createDirectories(Library::userFolder());
		system::openDirectory(Library::userFolder());
	}));
	if (module->couldNotSaveLabels()) {
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Couldn't save the new knob names, so they are only in this patch"));
	}
	addProblems(menu, library);
}

void addSoundItems(ui::Menu* menu, M* module) {
	int64_t id = module->id;
	const std::string name = module->moduleName(), sound = module->soundName();
	if (name.empty()) {
		menu->addChild(createMenuLabel("Choose a module first, or use Add a module… in the MODULE menu"));
		return;
	}
	saveTexts(module);
	Library library = Library::load();
	const ModulePreset* preset = library.findModule(name);
	if (preset && !preset->sounds.empty())
		addPresetItems<SoundPreset>(menu, preset->sounds, module->soundName(), [=](const SoundPreset& sound) {
			if (M* m = findModule(id)) m->loadSound(sound);
		});
	else menu->addChild(createMenuLabel("No sounds for " + name + " yet"));
	menu->addChild(new ui::MenuSeparator);
	addSaveItem(menu, module, "Add a sound…", SaveMenu::SOUND);
	const SoundPreset* chosen = preset ? preset->findSound(sound) : nullptr;
	if (chosen && !chosen->factory) {
		addFileItem(menu, "Update " + sound, "", [=]() {
			M* m = findModule(id);
			return m ? saveSound(sound, m->getProgram(), true) : SaveResult::NO_NAME;
		});
		addFileItem(menu, "Delete " + sound + "…", "Delete " + sound + "? Click again", [=]() {
			SaveResult result = deleteSound(name, sound);
			M* m = findModule(id);
			if (m && result == SaveResult::SAVED) m->setPresetNames(name, "", m->getProgram().ownLabels);
			return result;
		});
	}
	if (chosen && chosen->noteChanged) {
		const SoundPreset builtIn = *chosen;
		menu->addChild(createMenuItem("Restore the built-in note", "", [=]() { if (M* m = findModule(id)) m->restoreNote(builtIn); }));
	}
	if (module->couldNotSaveNote()) {
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Couldn't save the new note, so it is only in this patch"));
	}
	addProblems(menu, library);
}

void addColumnItems(ui::Menu* menu, M* module, int column) {
	int64_t id = module->id;
	const Column& c = module->getColumn(column);
	menu->addChild(createMenuLabel(string::f("CV %d range: %g to %g V", column + 1, c.range.low, c.range.high)));
	for (Range range : {Range(0, 5), Range(0, 8), Range(0, 10), Range(-5, 5), Range(-10, 10)})
		menu->addChild(createMenuItem(string::f("%g to %g V", range.low, range.high), CHECKMARK(c.range == range), [=]() {
			if (M* m = findModule(id)) m->setRange(column, range);
		}));
	menu->addChild(createMenuItem("Other range…", "", [=]() {
		if (M* m = findModule(id)) createMenu<RangeMenu>()->build(m, column);
	}));
	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuItem("Used by this drum module", CHECKMARK(c.used), [=]() {
		if (M* m = findModule(id)) m->setUsed(column, !m->getColumn(column).used);
	}));
}

std::string resetText(M::Mode mode) {
	return mode == M::VARIATION ? "Reset all drift" : "Reset all velocity changes";
}

/** Gray when there is nothing to reset. */
void addResetItem(ui::Menu* menu, M* module, M::Mode mode) {
	int64_t id = module->id;
	menu->addChild(createMenuItem(resetText(mode), "", [=]() { if (M* m = findModule(id)) m->resetAmounts(mode); }, !module->hasAmounts(mode)));
}

void addVariesItem(ui::Menu* menu, M* module) {
	int64_t id = module->id;
	menu->addChild(createCheckMenuItem("Add drift in velocity mode", "",
		[=]() { M* m = findModule(id); return m && m->variesInVelocity(); },
		[=]() { if (M* m = findModule(id)) m->setVariesInVelocity(!m->variesInVelocity()); }));
}

////////////////////
// Controls, which DrumCvScreen draws
////////////////////

/** A click area that says what it does while the mouse is on it. It can also do
something on a Cmd-click (Ctrl on Windows and Linux) and on a right-click. Clicks that
do nothing here go to the panel. */
struct HintArea : ClickArea {
	std::function<std::string()> hint;
	std::function<void()> commandClick;
	std::function<void()> rightClick;
	ui::Tooltip* tooltip = nullptr;

	~HintArea() { hide(); }
	void hide() {
		if (!tooltip) return;
		APP->scene->removeChild(tooltip);
		delete tooltip;
		tooltip = nullptr;
	}
	void onButton(const ButtonEvent& e) override {
		if (rightClick && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_RIGHT) {
			rightClick();
			e.consume(this);
			return;
		}
		if (commandClick && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && (e.mods & RACK_MOD_MASK) == RACK_MOD_CTRL) {
			commandClick();
			e.consume(this);
			return;
		}
		if (click) ClickArea::onButton(e);
	}
	void onEnter(const EnterEvent& e) override {
		if (!settings::tooltips || tooltip) return;
		tooltip = new ui::Tooltip;
		APP->scene->addChild(tooltip);
	}
	void onLeave(const LeaveEvent& e) override { hide(); }
	void step() override {
		ClickArea::step();
		if (!tooltip) return;
		tooltip->text = hint();
		tooltip->box.pos = getAbsoluteOffset(box.size).round();
	}
};

/** The touch strip, which the panel shows. A press plays a hit. In VELOCITY it is harder
toward the right, and dragging then changes the strength for the next hit without playing. */
struct StrengthStrip : HintArea {
	M* module = nullptr;
	/** Where the mouse is, from the panel's left edge. */
	float mouse = 0;

	StrengthStrip() {
		hint = [this]() -> std::string {
			if (module->getMode() != M::VELOCITY) return "Click to play a hit";
			return string::f("Strength %.0f%%\nClick to play, drag to change it without playing\nTRIG and Space play %.0f%%",
				100 * drumcvlayout::strengthAt(mouse), 100 * module->getStrength());
		};
	}
	void onHover(const HoverEvent& e) override {
		HintArea::onHover(e);
		if (APP->event->getDraggedWidget() != this) mouse = box.pos.x + e.pos.x;
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		mouse = box.pos.x + e.pos.x;
		module->playStrength(drumcvlayout::strengthAt(mouse));
		e.consume(this);
	}
	void onDragMove(const DragMoveEvent& e) override {
		mouse += e.mouseDelta.x / getAbsoluteZoom();
		module->setStrength(drumcvlayout::strengthAt(mouse));
	}
};

/** Adds Cmd-click (Ctrl on Windows and Linux) to a control: it sets the amount that
the column's ring shows to 0. Rack uses Cmd-drag for fine
adjustment, so the control only hears of the click once the mouse has moved. */
template <class Control>
struct ResetsAmount : Control {
	static constexpr float CLICK_DISTANCE = 3; // the mouse may move this much in a click
	/** The CV, from 1 to 10. */
	int column = 0;

	void onButton(const widget::Widget::ButtonEvent& e) override {
		if (e.action == GLFW_PRESS)
			withCommand = maybeClick = e.button == GLFW_MOUSE_BUTTON_LEFT && (e.mods & RACK_MOD_MASK) == RACK_MOD_CTRL;
		Control::onButton(e);
	}
	void onDoubleClick(const widget::Widget::DoubleClickEvent& e) override {
		if (!withCommand) Control::onDoubleClick(e);
	}
	void onDragStart(const widget::Widget::DragStartEvent& e) override {
		moved = Vec();
		if (!maybeClick) Control::onDragStart(e);
	}
	void onDragMove(const widget::Widget::DragMoveEvent& e) override {
		if (maybeClick) {
			moved = moved.plus(e.mouseDelta);
			if (moved.norm() <= CLICK_DISTANCE) return;
			maybeClick = false;
			widget::Widget::DragStartEvent start;
			start.context = e.context;
			start.button = e.button;
			Control::onDragStart(start);
		}
		Control::onDragMove(e);
	}
	void onDragEnd(const widget::Widget::DragEndEvent& e) override {
		if (!maybeClick) {
			Control::onDragEnd(e);
			return;
		}
		maybeClick = false;
		M* m = static_cast<M*>(this->module);
		if (m && moved.norm() <= CLICK_DISTANCE) m->resetRing(column - 1);
	}

private:
	bool withCommand = false, maybeClick = false;
	Vec moved;
};

/** A knob, a ring, or a voltage to drag. */
struct VoltsControl : ResetsAmount<app::Knob> {
	/** Reacts only between these distances from its center. */
	float inside = 0, outside = INFINITY;

	VoltsControl() { smooth = false; } // a hit takes the voltage as it is
	bool covers(Vec pos) const {
		float distance = pos.minus(box.size.div(2)).norm();
		return distance >= inside && distance <= outside;
	}
	void onHover(const HoverEvent& e) override { if (covers(e.pos)) Knob::onHover(e); }
	void onHoverScroll(const HoverScrollEvent& e) override { if (covers(e.pos)) Knob::onHoverScroll(e); }
	void onButton(const ButtonEvent& e) override { if (covers(e.pos)) ResetsAmount::onButton(e); }
	void appendContextMenu(ui::Menu* menu) override {
		if (!module) return;
		menu->addChild(new ui::MenuSeparator);
		addColumnItems(menu, static_cast<M*>(module), column - 1);
	}
};

struct LabelBox : TextBox {
	int column = 0;
	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_RIGHT) {
			addColumnItems(createMenu(), static_cast<M*>(module), column);
			e.consume(this);
			return;
		}
		TextBox::onButton(e);
	}
};

typedef ScreenWidget<DrumCvScreen> Display;

struct Shade : widget::TransparentWidget {
	Display* display = nullptr;
	void draw(const DrawArgs& args) override { display->screen.drawShade(args.vg); }
};

////////////////////
// The panel
////////////////////

struct DrumCvWidget : app::ModuleWidget {
	Display* display;
	/** For each CV, by mode. */
	std::vector<VoltsControl*> rings[2];
	/** For each CV, the amount of its input. */
	std::vector<VoltsControl*> cvRings;
	LabelBox* labels[COLUMNS];
	TextBox* note;

	M* drumModule() { return static_cast<M*>(module); }

	template <class T>
	T* addArea(drumcvlayout::Rect r) {
		T* area = createWidget<T>(Vec(r.x, r.y));
		area->box.size = Vec(r.w, r.h);
		addChild(area);
		return area;
	}
	void addClick(drumcvlayout::Rect r, std::function<void()> click, int mouseButton = GLFW_MOUSE_BUTTON_LEFT) {
		auto* area = addArea<ClickArea>(r);
		area->click = click;
		area->mouseButton = mouseButton;
	}
	VoltsControl* addControl(M* module, int column, int param, drumcvlayout::Rect r) {
		auto* control = createParam<VoltsControl>(Vec(r.x, r.y), module, param);
		control->box.size = Vec(r.w, r.h);
		control->column = column;
		addParam(control);
		return control;
	}
	/** Around the knob. */
	void addRing(M* module, std::vector<VoltsControl*>& group, int column, int param) {
		using namespace drumcvlayout;
		VoltsControl* ring = addControl(module, column, param, around(knob(column).x, knob(column).y, COLUMN_WIDTH, COLUMN_WIDTH));
		ring->inside = KNOB_RADIUS;
		ring->outside = COLUMN_WIDTH / 2;
		group.push_back(ring);
	}

	DrumCvWidget(M* module) {
		using namespace drumcvlayout;
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/DrumCv.svg")));
		addScrews(this);
		display = addArea<Display>({0, 0, WIDTH, HEIGHT});

		if (module) {
			addClick(MODULE, [=]() { addModuleItems(createMenu(), module); });
			addClick(SOUND, [=]() { addSoundItems(createMenu(), module); });
			addArea<StrengthStrip>(STRENGTH_STRIP)->module = module;
			for (M::Mode mode : {M::VARIATION, M::VELOCITY}) {
				bool velocity = mode == M::VELOCITY;
				auto* button = addArea<HintArea>(modeswitch::area(MODE_SWITCH, velocity));
				button->click = [=]() { module->setMode(mode); };
				button->commandClick = [=]() { module->resetAmounts(mode); };
				button->rightClick = [=]() {
					ui::Menu* menu = createMenu();
					addResetItem(menu, module, mode);
					if (velocity) addVariesItem(menu, module);
				};
				button->hint = [=]() {
					return std::string(velocity ? "Velocity: hits change with their strength" : "Drift: hits vary at random")
						+ "\n" RACK_MOD_CTRL_NAME "-click resets all " + (velocity ? "velocity\nRight-click to add drift" : "drift");
				};
			}
			auto* caption = addArea<HintArea>(modeswitch::captionArea(MODE_SWITCH, PLAY_CAPTIONS));
			caption->commandClick = [=]() { module->resetAllAmounts(); };
			caption->hint = []() { return std::string(RACK_MOD_CTRL_NAME "-click resets all drift and velocity"); };
			// Under the rest of the column, for its menu.
			const float top = KNOBS - COLUMN_WIDTH / 2, bottom = IN_JACKS - standard::JACK_SIZE / 2;
			for (int c = 0; c < COLUMNS; c++)
				addClick(around(columnX(c + 1), (top + bottom) / 2, COLUMN_WIDTH, bottom - top),
					[=]() { addColumnItems(createMenu(), module, c); }, GLFW_MOUSE_BUTTON_RIGHT);
		}

		auto* modeSwitch = createParamCentered<ModeSwitch>(Vec(MODE_SWITCH.x, MODE_SWITCH.y), module, M::MODE_PARAM);
		if (module) {
			modeSwitch->toggle = [=]() { module->setMode(module->getMode() == M::VELOCITY ? M::VARIATION : M::VELOCITY); };
			modeSwitch->commandClick = [=]() { module->resetAllAmounts(); };
			modeSwitch->fillMenu = [=](ui::Menu* menu) {
				menu->addChild(new ui::MenuSeparator);
				for (M::Mode mode : {M::VARIATION, M::VELOCITY}) addResetItem(menu, module, mode);
				addVariesItem(menu, module);
			};
		}
		addParam(modeSwitch);

		// Of each column's rings, only one can be seen and used, see update().
		for (int c = 0; c < COLUMNS; c++) {
			addRing(module, rings[M::VARIATION], c + 1, M::VARIATION_PARAM + c);
			addRing(module, rings[M::VELOCITY], c + 1, M::VELOCITY_PARAM + c);
			addRing(module, cvRings, c + 1, M::CV_AMOUNT_PARAM + c);
			Point p = knob(c + 1);
			addControl(module, c + 1, M::VOLTS_PARAM + c, around(p.x, p.y, 2 * KNOB_RADIUS, 2 * KNOB_RADIUS))->outside = KNOB_RADIUS;
		}
		addTexts(module);

		HitButton* button = createParamCentered<HitButton>(Vec(), module, M::PLAY_PARAM);
		button->lightId = M::HIT_LIGHT;
		button->setRadius(KNOB_RADIUS);
		button->box.pos = Vec(knob(0).x, knob(0).y).minus(button->box.size.div(2));
		addParam(button);
		addInput(createInputCentered<PJ301MPort>(Vec(columnX(0), IN_JACKS), module, M::TRIG_INPUT));
		for (int c = 0; c < COLUMNS; c++)
			addInput(createInputCentered<PJ301MPort>(Vec(columnX(c + 1), IN_JACKS), module, M::CV_INPUT + c));
		addInput(createInputCentered<PJ301MPort>(Vec(VELOCITY_IN.x, VELOCITY_IN.y), module, M::VELOCITY_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(columnX(0), OUT_JACKS), module, M::TRIG_OUTPUT));
		for (int c = 0; c < COLUMNS; c++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(columnX(c + 1), OUT_JACKS), module, M::CV_OUTPUT + c));
		addArea<Shade>({0, 0, WIDTH, HEIGHT})->display = display;
		update();
	}

	/** Rack may delete the panel while a text is still being edited. */
	~DrumCvWidget() { if (module) saveTexts(drumModule()); }

	bool isEditingLabel() {
		return std::find(std::begin(labels), std::end(labels), APP->event->selectedWidget) != std::end(labels);
	}

	void addTexts(M* module) {
		using namespace drumcvlayout;
		for (int c = 0; c < COLUMNS; c++) {
			LabelBox* label = labels[c] = addArea<LabelBox>(labelBox(c + 1));
			label->setUpLabel(M::LABEL_TEXT + c, LABEL_LENGTH);
			label->module = module;
			label->column = c;
			if (!module) label->text = display->screen.columns[c].label;
		}
		for (int c = 0; c < COLUMNS; c++) {
			labels[c]->nextField = labels[(c + 1) % COLUMNS];
			labels[c]->prevField = labels[(c + COLUMNS - 1) % COLUMNS];
		}
		note = addArea<TextBox>(NOTE);
		note->padX = NOTE_PAD;
		note->module = module;
		note->textId = M::NOTE_TEXT;
		note->fontSize = DISPLAY_TEXT;
		note->smallestSize = LABEL_TEXT;
		note->useMono();
	}

	void update() {
		DrumCvScreen& s = display->screen;
		if (M* m = drumModule()) {
			s.module = m->moduleName();
			s.sound = m->soundName();
			s.velocityMode = m->getMode() == M::VELOCITY;
			s.settings = m->getSettings();
			s.cvAmounts = m->getCvAmounts();
			for (int c = 0; c < COLUMNS; c++) {
				s.columns[c] = m->getColumn(c);
				s.patched[c] = m->isPatched(c);
			}
		}
		s.showsNoteHint = note->text.empty() && APP->event->getSelectedWidget() != note;
		for (int mode : {M::VARIATION, M::VELOCITY})
			for (VoltsControl* ring : rings[mode]) ring->visible = mode == s.velocityMode && !s.patched[ring->column - 1];
		for (VoltsControl* ring : cvRings) ring->visible = s.patched[ring->column - 1];
		for (int c = 0; c < COLUMNS; c++) labels[c]->color.a = s.columns[c].used ? 1.f : DrumCvScreen::FAINT;
	}

	void step() override {
		if (module && !isEditingLabel()) drumModule()->saveLabels();
		if (module && APP->event->selectedWidget != note) drumModule()->saveNote();
		update();
		ModuleWidget::step();
	}

	/** Space plays a hit, wherever the mouse is over the panel. While a text is edited,
	Rack gives the key to that instead. */
	void onHoverKey(const HoverKeyEvent& e) override {
		if (module && e.key == GLFW_KEY_SPACE && (e.mods & RACK_MOD_MASK) == 0) {
			if (e.action == GLFW_PRESS) drumModule()->playHit();
			if (e.action == GLFW_PRESS || e.action == GLFW_REPEAT) e.consume(this);
			return;
		}
		ModuleWidget::onHoverKey(e);
	}

	void appendContextMenu(ui::Menu* menu) override {
		M* m = drumModule();
		int64_t id = m->id;
		menu->addChild(new ui::MenuSeparator);
		for (M::Mode mode : {M::VARIATION, M::VELOCITY}) addResetItem(menu, m, mode);
		addVariesItem(menu, m);
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Wait between CV and trigger", string::f("%d ms", m->getSettleMs()), [=](ui::Menu* menu) {
			for (int ms : M::SETTLE_MS)
				menu->addChild(createCheckMenuItem(string::f("%d ms", ms), "",
					[=]() { M* m = findModule(id); return m && m->getSettleMs() == ms; },
					[=]() { if (M* m = findModule(id)) m->setSettleMs(ms); }));
		}));
		menu->addChild(createSubmenuItem("CV ranges", "", [=](ui::Menu* menu) {
			for (int c = 0; c < COLUMNS; c++) {
				const Column& column = m->getColumn(c);
				menu->addChild(createSubmenuItem(string::f("%d  ", c + 1) + column.label, column.used ? string::f("%g to %g V", column.range.low, column.range.high) : "not used",
					[=](ui::Menu* menu) { if (M* m = findModule(id)) addColumnItems(menu, m, c); }));
			}
		}));
	}
};

} // namespace

Model* modelDrumCv = createModel<DrumCvModule, DrumCvWidget>("DrumCV");
