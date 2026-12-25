// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DrumCvModule.hpp"

using namespace rack;
using namespace drumcv;

constexpr int DrumCvModule::SETTLE_MS[3];

namespace {

struct ProgramEdit : history::ModuleAction {
	Program before, after;
	bool editsLabels = false, editsNote = false;

	void change(const Program& from, const Program& to) {
		auto* module = dynamic_cast<DrumCvModule*>(APP->engine->getModule(moduleId));
		if (!module) return;
		// While their drum module and sound are still chosen.
		module->saveLabels();
		module->saveNote();
		module->changeProgram(from, to);
		if (editsLabels) module->setLabelsEdited();
		if (editsNote) module->setNoteEdited();
	}
	void undo() override { change(after, before); }
	void redo() override { change(before, after); }
};

} // namespace

DrumCvModule::DrumCvModule() : TextModule(TEXTS_LEN) {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	for (int first : {VOLTS_PARAM, VELOCITY_PARAM, VARIATION_PARAM})
		for (int c = 0; c < COLUMNS; c++)
			configParam(first + c, 0.f, 1.f, 0.f, "", " V"); // see updateQuantities()
	configParam(TRIGGER_PARAM, 0.f, HIGHEST_TRIGGER, DEFAULT_TRIGGER, "Trigger", " V");
	configParam(TRIGGER_VELOCITY_PARAM, -TRIGGER_RANGE.mostVelocity(), TRIGGER_RANGE.mostVelocity(), 0.f, "Trigger velocity amount", " V");
	configSwitch(MODE_PARAM, 0.f, 1.f, VARIATION, "Hits change by", {"Variation", "Velocity"});
	for (int param : {TRIGGER_PARAM, TRIGGER_VELOCITY_PARAM, MODE_PARAM}) paramQuantities[param]->randomizeEnabled = false;
	configButton(PLAY_PARAM, "Play a hit");
	for (int c = 0; c < COLUMNS; c++) configParam(CV_AMOUNT_PARAM + c, -1.f, 1.f, 0.f, "", "%", 0.f, 100.f)->randomizeEnabled = false;
	// What a Cmd-click does, for the tooltips.
	const std::string click = RACK_MOD_CTRL_NAME "-click";
	for (int c = 0; c < COLUMNS; c++) {
		paramQuantities[VOLTS_PARAM + c]->description = click + " resets the amount that its ring shows";
		for (int first : {VELOCITY_PARAM, VARIATION_PARAM, CV_AMOUNT_PARAM}) paramQuantities[first + c]->description = click + " resets it";
	}
	paramQuantities[TRIGGER_VELOCITY_PARAM]->description = click + " resets it";
	paramQuantities[PLAY_PARAM]->description = "Space plays a hit too, with the mouse anywhere over the module\n" + click + " resets the trigger's velocity amount if it shows";
	configInput(TRIG_INPUT, "Trigger");
	configInput(VELOCITY_INPUT, "Velocity");
	configOutput(TRIG_OUTPUT, "Trigger");
	configLight(HIT_LIGHT, "Trigger");
	for (int c = 0; c < COLUMNS; c++) {
		configInput(CV_INPUT + c, "")->description = "Turns this CV's ring into the input's amount, from -100 to 100%";
		configOutput(CV_OUTPUT + c, "");
	}
	setColumns(defaultColumns());
	seed(rack::random::u32());
}

////////////////////
// The engine
////////////////////

CvInputs DrumCvModule::getCvInputs() {
	CvInputs now;
	for (int c = 0; c < COLUMNS; c++) {
		now.patched[c] = isPatched(c);
		now.volts[c] = inputs[CV_INPUT + c].getVoltage();
	}
	return now;
}

std::array<Range, COLUMNS> DrumCvModule::getLimits() {
	std::array<Range, COLUMNS> now;
	for (int c = 0; c < COLUMNS; c++) now[c] = limits[c];
	return now;
}

bool DrumCvModule::followsInput() {
	return getMode() == VELOCITY && inputs[VELOCITY_INPUT].isConnected();
}

void DrumCvModule::processHits(float dt) {
	auto play = [&](float hardness) {
		CvInputs noCv = getCvInputs();
		noCv.volts = {};
		const auto limits = getLimits();
		player.hit(makeHit(withInputs(getSettings(), noCv, {}), limits, hardness, {}), makeHit(getPlayed(), limits, hardness, offsets));
	};
	auto start = [&](float hardness, float followSeconds) {
		offsets = getMode() == VARIATION || velocityVaries ? random.nextOffsets() : Numbers{};
		follow = followSeconds;
		play(hardness);
	};
	int strength = strengthRequested.exchange(-1);
	bool trigger = input.process(inputs[TRIG_INPUT].getVoltageSum());
	trigger |= button.process(params[PLAY_PARAM].getValue());
	trigger |= hitRequested.exchange(false);

	if (strength >= 0 && getMode() == VELOCITY) {
		start(hardnessOf(strength), 0.f);
		lights[STRENGTH_LIGHT + strength].setBrightness(1.f);
	}
	else if (trigger && followsInput()) start(hardnessFromVelocity(inputs[VELOCITY_INPUT].getVoltage()), FOLLOW_SECONDS);
	// Without a velocity it's the hardest hit, or in VARIATION the knobs alone.
	else if (trigger) start(getMode() == VELOCITY ? 1.f : 0.f, 0.f);
	else if (follow > 0.f) {
		// This starts the wait again only if the velocity changes.
		if (followsInput()) play(hardnessFromVelocity(inputs[VELOCITY_INPUT].getVoltage()));
		follow -= dt;
	}
}

void DrumCvModule::followCvs() {
	const Numbers volts = getPlayed().volts;
	const auto limits = getLimits();
	for (int c = 0; c < COLUMNS; c++) {
		if (!isPatched(c)) continue;
		player.takeLate(c, limits[c].clamp(volts[c]));
		player.held.shifts[c] = 0.f; // what the last hit added before the cable was there
	}
	player.follow(volts, limits);
}

void DrumCvModule::process(const ProcessArgs& args) {
	processHits(args.sampleTime);
	outputs[TRIG_OUTPUT].setVoltage(player.process(settleMs / 1000.f, args.sampleTime));
	followCvs();
	for (int c = 0; c < COLUMNS; c++) outputs[CV_OUTPUT + c].setVoltage(player.held.volts[c]);
	lights[HIT_LIGHT].setBrightnessSmooth(player.isPulsing() ? 1.f : 0.f, args.sampleTime);
	for (int i = 0; i < STRENGTHS; i++) lights[STRENGTH_LIGHT + i].setBrightnessSmooth(0.f, args.sampleTime, 10.f);
}

void DrumCvModule::processBypass(const ProcessArgs& args) {
	// Hits are ignored, and none is left over for later.
	input.process(inputs[TRIG_INPUT].getVoltageSum());
	button.process(params[PLAY_PARAM].getValue());
	strengthRequested = -1;
	hitRequested = false;
	follow = 0.f;
	player.cancel();
	for (engine::Output& output : outputs) output.setVoltage(0.f);
	for (engine::Light& light : lights) light.setBrightness(0.f);
}

////////////////////
// Knobs and columns
////////////////////

DrumCvModule::Mode DrumCvModule::getMode() {
	return params[MODE_PARAM].getValue() > 0.5f ? VELOCITY : VARIATION;
}

void DrumCvModule::setMode(Mode mode) {
	if (mode == getMode()) return;
	auto* action = new history::ParamChange;
	action->name = "change what hits change by";
	action->moduleId = id;
	action->paramId = MODE_PARAM;
	action->oldValue = getMode();
	action->newValue = mode;
	APP->engine->setParamValue(this, MODE_PARAM, mode);
	APP->history->push(action);
}

struct DrumCvModule::VariesChange : history::ModuleAction {
	bool varies;
	void apply(bool to) {
		if (auto* m = dynamic_cast<DrumCvModule*>(APP->engine->getModule(moduleId))) m->velocityVaries = to;
	}
	void undo() override { apply(!varies); }
	void redo() override { apply(varies); }
};

void DrumCvModule::setVariesInVelocity(bool varies) {
	if (varies == velocityVaries) return;
	auto* action = new VariesChange;
	action->name = varies ? "add variation in velocity mode" : "leave out variation in velocity mode";
	action->moduleId = id;
	action->varies = varies;
	velocityVaries = varies;
	APP->history->push(action);
}

Settings DrumCvModule::getSettings() {
	Settings s;
	for (int c = 0; c < COLUMNS; c++) {
		s.volts[c] = params[VOLTS_PARAM + c].getValue();
		s.velocity[c] = params[VELOCITY_PARAM + c].getValue();
		s.variation[c] = params[VARIATION_PARAM + c].getValue();
	}
	s.trigger = params[TRIGGER_PARAM].getValue();
	s.triggerVelocity = params[TRIGGER_VELOCITY_PARAM].getValue();
	return s;
}

Numbers DrumCvModule::getCvAmounts() {
	Numbers amounts;
	for (int c = 0; c < COLUMNS; c++) amounts[c] = params[CV_AMOUNT_PARAM + c].getValue();
	return amounts;
}

void DrumCvModule::updateQuantities(int column) {
	const Range& range = columns[column].range;
	const std::string& label = getText(LABEL_TEXT + column);
	std::string name = label.empty() ? string::f("CV %d", column + 1) : label;
	auto update = [&](int param, const std::string& name, float low, float high, float otherwise) {
		engine::ParamQuantity* q = paramQuantities[param];
		q->name = name;
		q->minValue = low;
		q->maxValue = high;
		q->defaultValue = otherwise;
	};
	update(VOLTS_PARAM + column, name, range.low, range.high, range.clamp(0.f));
	update(VELOCITY_PARAM + column, name + " velocity amount", -range.mostVelocity(), range.mostVelocity(), 0.f);
	update(VARIATION_PARAM + column, name + " variation amount", 0.f, range.mostVariation(), 0.f);
	paramQuantities[CV_AMOUNT_PARAM + column]->name = name + " CV amount";
	inputInfos[CV_INPUT + column]->name = name + " CV";
	outputInfos[CV_OUTPUT + column]->name = string::f("%d: ", column + 1) + name;
}

void DrumCvModule::setText(int id, const std::string& text) {
	if (id == NOTE_TEXT) {
		TextModule::setText(id, text);
		return;
	}
	std::string label = shortLabel(text);
	TextModule::setText(id, label);
	columns[id - LABEL_TEXT].label = label;
	updateQuantities(id - LABEL_TEXT);
}

std::string DrumCvModule::textEditName(int id) const {
	return id == NOTE_TEXT ? "edit drum note" : "rename CV";
}

void DrumCvModule::setColumns(const Columns& to) {
	columns = to;
	for (int c = 0; c < COLUMNS; c++) {
		limits[c] = to[c].limits();
		setText(LABEL_TEXT + c, to[c].label); // updates the quantities too
	}
}

void DrumCvModule::saveLabels() {
	if (!labelsEdited) return;
	labelsEdited = false;
	const Labels labels = labelsOf(columns);
	SaveResult result = drumcv::saveLabels(presetModule, labels);
	saveFailed = result == SaveResult::FAILED;
	ownLabels = result != SaveResult::SAVED;
	if (ownLabels) return;
	for (int64_t otherId : APP->engine->getModuleIds()) {
		auto* other = dynamic_cast<DrumCvModule*>(APP->engine->getModule(otherId));
		if (!other || other->presetModule != presetModule || other->ownLabels) continue;
		for (int c = 0; c < COLUMNS; c++) other->setText(LABEL_TEXT + c, labels[c]);
	}
}

void DrumCvModule::saveNote() {
	if (!noteEdited) return;
	noteEdited = false;
	const std::string& note = getText(NOTE_TEXT);
	unsavedNote = {};
	if (drumcv::saveNote(presetModule, presetSound, note) == SaveResult::FAILED) unsavedNote = {presetModule, presetSound, note};
}

bool DrumCvModule::couldNotSaveNote() const {
	return !presetSound.empty() && unsavedNote == std::array<std::string, 3>{presetModule, presetSound, getText(NOTE_TEXT)};
}

////////////////////
// Programs
////////////////////

Program DrumCvModule::getProgram() {
	Program p;
	p.module = presetModule;
	p.sound = presetSound;
	p.note = getText(NOTE_TEXT);
	p.columns = columns;
	p.ownLabels = ownLabels;
	p.settings = getSettings();
	p.cvAmounts = getCvAmounts();
	return p;
}

void DrumCvModule::changeProgram(const Program& from, const Program& to) {
	presetModule = to.module;
	presetSound = to.sound;
	ownLabels = to.ownLabels;
	setText(NOTE_TEXT, to.note);
	setColumns(to.columns);
	auto change = [&](int param, float before, float after) {
		if (before != after) APP->engine->setParamValue(this, param, after);
	};
	const Settings &a = from.settings, &b = to.settings;
	for (int c = 0; c < COLUMNS; c++) {
		change(VOLTS_PARAM + c, a.volts[c], b.volts[c]);
		change(VELOCITY_PARAM + c, a.velocity[c], b.velocity[c]);
		change(VARIATION_PARAM + c, a.variation[c], b.variation[c]);
		change(CV_AMOUNT_PARAM + c, from.cvAmounts[c], to.cvAmounts[c]);
	}
	change(TRIGGER_PARAM, a.trigger, b.trigger);
	change(TRIGGER_VELOCITY_PARAM, a.triggerVelocity, b.triggerVelocity);
}

void DrumCvModule::edit(const std::string& name, const Program& to, bool editsLabels, bool editsNote) {
	auto* action = new ProgramEdit;
	action->name = name;
	action->moduleId = id;
	action->before = getProgram();
	action->after = to;
	action->editsLabels = editsLabels;
	action->editsNote = editsNote;
	clampSettings(action->after.settings, action->after.columns);
	action->redo();
	APP->history->push(action);
}

void DrumCvModule::setRange(int column, Range range) {
	if (!range.isValid()) return;
	Program p = getProgram();
	p.columns[column].range = range;
	edit("set voltage range", p);
}

void DrumCvModule::setUsed(int column, bool used) {
	Program p = getProgram();
	p.columns[column].used = used;
	edit(used ? "use CV" : "stop using CV", p);
}

static void putSound(Program& p, const SoundPreset& sound) {
	p.sound = sound.name;
	p.note = sound.note;
	p.settings = sound.settings;
}

void DrumCvModule::loadModule(const ModulePreset& preset) {
	Program p = getProgram();
	p.module = preset.name;
	p.columns = preset.columns;
	p.ownLabels = false;
	p.sound = p.note = "";
	if (!preset.sounds.empty()) putSound(p, preset.sounds.front());
	edit("load drum module", p);
}

void DrumCvModule::loadSound(const SoundPreset& sound) {
	Program p = getProgram();
	putSound(p, sound);
	edit("load drum sound", p);
}

static Settings withoutAmounts(Settings s, DrumCvModule::Mode mode) {
	if (mode == DrumCvModule::VARIATION) s.variation = {};
	else {
		s.velocity = {};
		s.triggerVelocity = 0;
	}
	return s;
}

bool DrumCvModule::hasAmounts(Mode mode) {
	const Settings s = getSettings();
	return !(withoutAmounts(s, mode) == s);
}

void DrumCvModule::resetAmounts(Mode mode) {
	if (!hasAmounts(mode)) return; // no empty undo step
	Program p = getProgram();
	p.settings = withoutAmounts(p.settings, mode);
	edit(mode == VARIATION ? "reset all variation" : "reset all velocity", p);
}

/** Sets the amount that a ring shows to 0. Returns whether it wasn't yet. */
static bool clearRing(Program& p, DrumCvModule::Mode mode, bool patched, int column) {
	if (column == 0 && mode == DrumCvModule::VARIATION) return false; // the trigger doesn't vary
	Numbers& amounts = patched ? p.cvAmounts : mode == DrumCvModule::VARIATION ? p.settings.variation : p.settings.velocity;
	float& amount = column == 0 ? p.settings.triggerVelocity : amounts[column - 1];
	if (amount == 0) return false;
	amount = 0;
	return true;
}

void DrumCvModule::resetRings() {
	Program p = getProgram();
	bool changed = false;
	for (int column = 0; column <= COLUMNS; column++) changed |= clearRing(p, getMode(), column > 0 && isPatched(column - 1), column);
	if (changed) edit("reset rings", p); // no empty undo step
}

void DrumCvModule::resetRing(int column) {
	const bool patched = column > 0 && isPatched(column - 1);
	Program p = getProgram();
	if (clearRing(p, getMode(), patched, column))
		edit(patched ? "reset CV amount" : getMode() == VARIATION ? "reset variation" : "reset velocity", p);
}

void DrumCvModule::restoreLabels(const ModulePreset& preset) {
	Program p = getProgram();
	setLabels(p.columns, preset.factoryLabels);
	edit("restore built-in CV names", p, true);
}

void DrumCvModule::restoreNote(const SoundPreset& sound) {
	Program p = getProgram();
	p.note = sound.factoryNote;
	edit("restore built-in note", p, false, true);
}

void DrumCvModule::setPresetNames(const std::string& module, const std::string& sound, bool ownLabels) {
	Program p = getProgram();
	p.module = module;
	p.sound = sound;
	p.ownLabels = ownLabels;
	edit("name drum preset", p);
}

////////////////////
// Saving
////////////////////

void DrumCvModule::onReset(const ResetEvent& e) {
	setColumns(defaultColumns());
	setText(NOTE_TEXT, "");
	presetModule = presetSound = "";
	ownLabels = labelsEdited = noteEdited = false;
	settleMs = SETTLE_MS[0];
	velocityVaries = false;
	Module::onReset(e); // the knobs, to the defaults of the ranges above
}

json_t* DrumCvModule::dataToJson() {
	json_t* root = json_object();
	json_object_set_new(root, "module", json_string(presetModule.c_str()));
	json_object_set_new(root, "sound", json_string(presetSound.c_str()));
	json_object_set_new(root, "note", json_string(getText(NOTE_TEXT).c_str()));
	json_object_set_new(root, "columns", columnsToJson(columns));
	// Edited labels aren't the drum module's until they are saved.
	json_object_set_new(root, "labelsFollowModule", json_boolean(!ownLabels && !labelsEdited));
	json_object_set_new(root, "settleMs", json_integer(settleMs));
	json_object_set_new(root, "variesInVelocity", json_boolean(velocityVaries));
	return root;
}

void DrumCvModule::fromJson(json_t* root) {
	// Rack restores the knobs before dataFromJson(), and holds each within its
	// range, so the ranges have to be there first.
	Columns saved;
	if (columnsFromJson(json_object_get(json_object_get(root, "data"), "columns"), saved)) setColumns(saved);
	Module::fromJson(root);
}

void DrumCvModule::dataFromJson(json_t* root) {
	auto text = [&](const char* key, const std::string& otherwise) {
		json_t* value = json_object_get(root, key);
		return json_is_string(value) ? std::string(json_string_value(value)) : otherwise;
	};
	Program before = getProgram(), after = before;
	after.module = text("module", before.module);
	after.sound = text("sound", before.sound);
	after.note = text("note", before.note);
	columnsFromJson(json_object_get(root, "columns"), after.columns);
	// Before version 2.5.1 labels were only in the patch, so any that aren't the drum module's
	// were typed there.
	after.ownLabels = !json_is_true(json_object_get(root, "labelsFollowModule"));
	Library library = Library::load();
	if (const ModulePreset* preset = library.findModule(after.module)) {
		const Labels saved = labelsOf(after.columns), current = labelsOf(preset->columns);
		if (saved == current || (preset->factory && saved == preset->factoryLabels)) after.ownLabels = false;
		if (!after.ownLabels) setLabels(after.columns, current);
	}
	labelsEdited = saveFailed = noteEdited = false;
	clampSettings(after.settings, after.columns);
	changeProgram(before, after);
	int ms = json_integer_value(json_object_get(root, "settleMs"));
	for (int choice : SETTLE_MS)
		if (ms == choice) settleMs = ms;
	// Up to version 2.4.1 the variation always counted. Those patches leave it out now.
	velocityVaries = json_is_true(json_object_get(root, "variesInVelocity"));
}
