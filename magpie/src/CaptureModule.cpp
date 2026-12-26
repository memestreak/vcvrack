// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "CaptureModule.hpp"
#include "PadCore.hpp"

using namespace rack;
using namespace capture;

constexpr const char* CaptureModule::UNNAMED;
constexpr int CaptureModule::SILENCE_DB[5];
constexpr int CaptureModule::LONGEST_SECONDS[5];
constexpr float CaptureModule::SOFTEST_VOLTS[6];

CaptureModule::CaptureModule() : TextModule(TEXTS_LEN), folder(defaultFolder()) {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	configParam(LAYERS_PARAM, 1.f, SLOTS, DEFAULT_LAYERS, "Layers")->snapEnabled = true;
	configSwitch(MODE_PARAM, 0.f, 1.f, VARIATION, "Variation mode", {"Drift", "Velocity"});
	for (int i = 0; i < SLOTS; i++) configButton(PAD_PARAM + i, string::f("Pad %d", i + 1));
	for (engine::ParamQuantity* quantity : paramQuantities) quantity->randomizeEnabled = false;
	configInput(LEFT_INPUT, "Left/mono audio");
	configInput(RIGHT_INPUT, "Right audio");
	configInput(TRIG_INPUT, "Selected pad trigger");
	configOutput(TRIG_OUTPUT, "Trigger");
	configOutput(VELOCITY_OUTPUT, "Velocity");
	configOutput(LEFT_OUTPUT, "Left/mono audio");
	configOutput(RIGHT_OUTPUT, "Right audio");
}

CaptureModule::~CaptureModule() {}

////////////////////
// The audio thread
////////////////////

void CaptureModule::receiveMessages() {
	while (!messages.empty()) {
		Message message = messages.shift();
		if (message.slot >= 0) pads[message.slot] = message.pad;
		else player.play(message.list);
		received++;
	}
}

void CaptureModule::playPad(int slot) {
	const Pad& pad = pads[slot];
	if (!pad.used) return;
	selectedPad = slot;
	Playlist list;
	if (pad.take) list.add(pad.take, slot);
	else testHit.start(slot, pad.velocity);
	playingAll = false;
	player.play(list);
}

void CaptureModule::process(const ProcessArgs& args) {
	receiveMessages();
	bool triggered = padTrigger.process(inputs[TRIG_INPUT].getVoltageSum(), 0.1f, 1.f);
	if (triggered && job != RUNNING) playPad(selectedPad);
	for (int i = 0; i < SLOTS; i++) {
		// Low thresholds, for buttons that send how hard they were pressed.
		bool pressed = padButtons[i].process(params[PAD_PARAM + i].getValue(), 0.02f, 0.05f);
		if (pressed && job != RUNNING) playPad(i);
	}
	run(args);
}

void CaptureModule::run(const ProcessArgs& args) {
	Input &inL = inputs[LEFT_INPUT], &inR = inputs[RIGHT_INPUT];
	// One cable is mono, on whichever side it is.
	bool stereo = inL.isConnected() && inR.isConnected();
	float in[2] = {inL.isConnected() ? inL.getVoltageSum() : inR.getVoltageSum(), inR.getVoltageSum()};
	if (!stereo) in[1] = in[0];

	float trigger = 0;
	if (job == RUNNING) {
		requestedHit = -1;
		testHit = TestHit();
		if (cancelRequested) job = CANCELED;
		else {
			Recorder::Status status = recorder.process(in);
			trigger = recorder.trigger;
			velocityOut = recorder.velocity;
			recordingIndex = recorder.current;
			// After this, the recorder is the main thread's.
			if (status != Recorder::RUNNING) job = status == Recorder::DONE ? DONE : NO_SOUND;
		}
	}
	else {
		int slot = requestedHit.exchange(-1);
		if (slot >= 0) testHit.start(slot, requestedVelocity);
		if (testHit.slot >= 0) velocityOut = testHit.velocity;
		trigger = testHit.process(args.sampleRate);
	}
	outputs[TRIG_OUTPUT].setVoltage(trigger);
	outputs[VELOCITY_OUTPUT].setVoltage(velocityOut);

	float left, right;
	player.process(args.sampleRate, left, right);
	playingSlot = player.slot() >= 0 ? player.slot() : testHit.slot;
	pad::Stereo out = pad::routeAudio(true, true, outputs[RIGHT_OUTPUT].isConnected(), in[0] + left, in[1] + right);
	outputs[LEFT_OUTPUT].setVoltage(out.left);
	outputs[RIGHT_OUTPUT].setVoltage(out.right);
}

void CaptureModule::processBypass(const ProcessArgs& args) {
	// The sound still goes through. Everything else stops.
	if (job == RUNNING) cancelRequested = true;
	requestedHit = -1;
	testHit = TestHit();
	receiveMessages();
	padTrigger.process(inputs[TRIG_INPUT].getVoltageSum(), 0.1f, 1.f);
	for (int i = 0; i < SLOTS; i++) padButtons[i].process(params[PAD_PARAM + i].getValue(), 0.02f, 0.05f);
	player.play(Playlist());
	run(args);
}

////////////////////
// Recording
////////////////////

int CaptureModule::getLayers() {
	return math::clamp((int) std::round(params[LAYERS_PARAM].getValue()), 1, SLOTS);
}

CaptureModule::Mode CaptureModule::getMode() {
	return params[MODE_PARAM].getValue() > 0.5f ? VELOCITY : VARIATION;
}

void CaptureModule::setParam(int param, float value, const std::string& name) {
	float old = params[param].getValue();
	if (value == old || isRecording()) return;
	auto* action = new history::ParamChange;
	action->name = name;
	action->moduleId = id;
	action->paramId = param;
	action->oldValue = old;
	action->newValue = value;
	say("");
	APP->engine->setParamValue(this, param, value);
	APP->history->push(action);
}

void CaptureModule::setLayers(int layers) {
	setParam(LAYERS_PARAM, math::clamp(layers, 1, SLOTS), "change number of layers");
}

void CaptureModule::setMode(Mode mode) { setParam(MODE_PARAM, mode, "change variation mode"); }

float CaptureModule::nextVelocity(int slot) {
	return getMode() == VELOCITY ? velocityOf(slot, getLayers(), softestVolts) : HARDEST_VOLTS;
}

void CaptureModule::startRecording(const std::vector<int>& slots, const std::vector<float>& velocities, bool replacesAll) {
	bool left = inputs[LEFT_INPUT].isConnected(), right = inputs[RIGHT_INPUT].isConnected();
	if (isBypassed()) return;
	if (!left && !right) {
		say("Patch the drum's sound to AUDIO IN first", true);
		return;
	}
	send(Playlist()); // stop playing
	recorder.prepare(velocities, left && right ? 2 : 1, APP->engine->getSampleRate(),
		FULL_SCALE_VOLTS * std::pow(10.f, silenceDb / 20.f), longestSeconds);
	recordingSlots = slots;
	this->replacesAll = replacesAll;
	recordingMode = getMode();
	recordingIndex = 0;
	cancelRequested = false;
	say("");
	job = RUNNING;
}

void CaptureModule::pressCapture() {
	update();
	if (isRecording()) {
		cancelRequested = true;
		return;
	}
	std::vector<int> slots;
	std::vector<float> velocities;
	for (int i = 0; i < getLayers(); i++) {
		slots.push_back(i);
		velocities.push_back(nextVelocity(i));
	}
	startRecording(slots, velocities, true);
}

void CaptureModule::retake(int slot) {
	update();
	if (!isRecording() && current.takes[slot]) startRecording({slot}, {current.takes[slot]->velocity}, false);
}

void CaptureModule::hitSlot(int slot) {
	if (isRecording() || isBypassed() || slot >= getLayers()) return;
	send(Playlist()); // stop playing
	playingAll = false;
	requestedVelocity = nextVelocity(slot);
	requestedHit = slot;
}

void CaptureModule::onSampleRateChange(const SampleRateChangeEvent& e) {
	// Half a take at each rate would be no use.
	if (job == RUNNING) cancelRequested = true;
}

void CaptureModule::takeInHits(int end) {
	for (int i = newTakes.size(); i < end; i++)
		newTakes.push_back(std::make_shared<Take>(makeTake(recorder.recordings[i], recorder.channels, recorder.sampleRate())));
}

TakePtr CaptureModule::getShownTake(int slot) const {
	for (size_t i = 0; i < newTakes.size(); i++)
		if (recordingSlots[i] == slot) return newTakes[i];
	return current.takes[slot];
}

void CaptureModule::finishRecording() {
	if (job == CANCELED) say(count(current) ? "Canceled. The takes from before are still here" : "Canceled");
	else if (job == NO_SOUND) say(recorder.recordings.size() > 1 && recorder.current > 0
		? string::f("No sound from hit %d. Nothing was changed", recorder.current + 1) : "No sound came in. Nothing was changed", true);
	else {
		TakeSet next;
		next.mode = recordingMode;
		if (!replacesAll) next = current;
		std::string clipped, cut;
		takeInHits(recordingSlots.size());
		for (size_t i = 0; i < recordingSlots.size(); i++) {
			TakePtr take = newTakes[i];
			next.takes[recordingSlots[i]] = take;
			std::string number = string::f(" %d", recordingSlots[i] + 1);
			if (take->clipped) clipped += number;
			if (take->cut) cut += number;
		}
		next.saved = false;
		next.savedIn = next.savedName = next.savedAs = "";
		setTakes(next);
		if (!clipped.empty()) say("Too loud, clipped: take" + clipped, true);
		else if (!cut.empty()) say(string::f("Cut off at %d s: take", longestSeconds) + cut, true);
	}
	newTakes.clear();
	recorder = Recorder(); // frees its memory
	job = IDLE;
}

////////////////////
// Takes
////////////////////

int CaptureModule::count(const TakeSet& set) {
	return std::count_if(set.takes.begin(), set.takes.end(), [](const TakePtr& take) { return bool(take); });
}

std::vector<TakePtr> CaptureModule::getTakes() {
	std::vector<TakePtr> takes;
	for (const TakePtr& take : current.takes)
		if (take) takes.push_back(take);
	return takes;
}

void CaptureModule::setTakes(const TakeSet& next) {
	// An empty set is not worth going back to.
	if (count(current)) {
		for (const TakePtr& take : previous.takes)
			if (take) unused.push_back({take, -1});
		previous = current;
	}
	current = next;
	markForStorage();
}

void CaptureModule::clear() {
	update();
	if (isRecording() || !count(current)) return;
	send(Playlist()); // stop playing
	playingAll = false;
	setTakes(TakeSet());
	say("Cleared. The menu can bring the takes back");
}

void CaptureModule::removeTakes(const std::vector<int>& slots) {
	update();
	if (isRecording()) return;
	TakeSet next = current;
	for (int slot : slots) next.takes[slot] = nullptr;
	int removed = count(current) - count(next);
	if (!removed) return;
	// What was saved has more takes than this, so the rest is a new sound.
	next.saved = false;
	next.savedIn = next.savedName = next.savedAs = "";
	send(Playlist()); // stop playing
	playingAll = false;
	setTakes(next);
	say(string::f(removed == 1 ? "Removed %d take. The menu can bring it back" : "Removed %d takes. The menu can bring them back", removed));
}

void CaptureModule::bringBack() {
	update();
	if (isRecording() || !hasPrevious()) return;
	std::swap(current, previous);
	markForStorage();
	say("");
}

bool CaptureModule::send(const Playlist& list) {
	return send(Message{list, -1, Pad()});
}

bool CaptureModule::send(const Message& message) {
	if (messages.full()) return false;
	messages.push(message);
	sent++;
	return true;
}

bool CaptureModule::sendPads() {
	for (int i = 0; i < SLOTS; i++) {
		Pad next;
		next.used = isPadUsed(i);
		next.take = current.takes[i].get();
		if (next.used && !next.take) next.velocity = nextVelocity(i);
		if (next == sentPads[i]) continue;
		if (!send(Message{Playlist(), i, next})) return false;
		sentPads[i] = next;
	}
	return true;
}

void CaptureModule::clickPad(int slot) {
	if (isRecording() || !isPadUsed(slot)) return;
	selectedPad = slot;
	if (current.takes[slot]) playTake(slot);
	else hitSlot(slot);
}

void CaptureModule::playTake(int slot) {
	if (isRecording() || !current.takes[slot]) return;
	Playlist list;
	list.add(current.takes[slot].get(), slot);
	playingAll = false;
	send(list);
}

void CaptureModule::pressPlayAll() {
	if (isRecording()) return;
	Playlist list;
	if (!isPlayingAll())
		for (int i = 0; i < SLOTS; i++)
			if (current.takes[i]) list.add(current.takes[i].get(), i);
	if (send(list)) playingAll = list.count > 0;
}

int CaptureModule::activeSlot() const {
	if (job == RUNNING) return recordingSlots[recordingIndex];
	return playingSlot;
}

void CaptureModule::freeUnused() {
	for (Unused& u : unused)
		if (u.until < 0) {
			// Any message with it comes before this one, which stops them.
			if (!send(Playlist())) break;
			for (Unused& each : unused)
				if (each.until < 0) each.until = sent;
			break;
		}
	int done = received;
	unused.erase(std::remove_if(unused.begin(), unused.end(), [=](const Unused& u) { return u.until >= 0 && u.until <= done; }), unused.end());
}

void CaptureModule::update() {
	if (job == RUNNING) takeInHits(recordingIndex);
	else if (job != IDLE) finishRecording();
	// Rack's autosave keeps dataToJson() but doesn't call onSave(). Waiting for that
	// could leave older takes under these ones' name after a restart.
	if (storageDirty && !storageFailed) storeTakes();
	// The pads have to let go of a take before that is freed.
	if (sendPads()) freeUnused();
}

bool CaptureModule::isAlreadySaved(const std::string& name) {
	if (current.savedAs.empty() || current.savedIn != folder || current.savedName != cleanName(name)) return false;
	std::string path = system::join(folder, current.savedAs);
	// Up to 2.5.26 a single take got its own folder too. Saving that again sorts it.
	return count(current) == 1 ? system::isFile(path) : system::isDirectory(path);
}

SaveResult CaptureModule::save() {
	update();
	if (isRecording()) return SaveResult::NO_TAKES;
	if (!isAlreadySaved(getText(NAME_TEXT))) return saveNew(getText(NAME_TEXT));
	say("Already saved as " + current.savedAs);
	return SaveResult::ALREADY_SAVED;
}

SaveResult CaptureModule::saveNew(const std::string& name) {
	std::string savedAs;
	SaveResult result = saveSound(folder, name, getTakes(), current.mode == VELOCITY, savedAs);
	switch (result) {
		case SaveResult::SAVED:
			current.saved = true;
			current.savedIn = folder;
			current.savedName = cleanName(name);
			current.savedAs = savedAs;
			say("Saved " + savedAs);
			break;
		case SaveResult::ALREADY_SAVED: break; // saveSound() always makes a new one
		case SaveResult::NO_NAME: say("Type a name at the top first", true); break;
		case SaveResult::NO_TAKES: say("There is nothing to save yet", true); break;
		case SaveResult::FAILED: say("Couldn't save. Check the folder in the menu", true); break;
	}
	return result;
}

std::vector<std::string> CaptureModule::savedFiles() {
	return soundFiles(current.savedIn, current.savedName, current.savedAs, count(current), current.mode == VELOCITY);
}

std::vector<std::string> CaptureModule::getFiles(const std::vector<int>& slots) {
	update();
	if (isRecording() || std::none_of(slots.begin(), slots.end(), [&](int slot) { return bool(current.takes[slot]); })) return {};
	std::string name = getText(NAME_TEXT);
	if (cleanName(name).empty()) name = UNNAMED;
	std::vector<std::string> files = savedFiles();
	// Someone may have moved or renamed single files.
	bool complete = !files.empty() && std::all_of(files.begin(), files.end(), [](const std::string& path) { return system::isFile(path); });
	if (!isAlreadySaved(name) || !complete) {
		if (saveNew(name) != SaveResult::SAVED) return {};
		files = savedFiles();
	}
	std::vector<std::string> wanted;
	// The files are numbered without gaps, even if a slot before one is empty.
	for (int slot : slots)
		if (current.takes[slot]) wanted.push_back(files[std::count_if(current.takes.begin(), current.takes.begin() + slot, [](const TakePtr& take) { return bool(take); })]);
	return wanted;
}

////////////////////
// The status line
////////////////////

void CaptureModule::say(const std::string& text, bool warns) {
	message = text;
	messageWarns = warns;
}

CaptureModule::StatusLine CaptureModule::getStatus() {
	if (job == RUNNING) {
		if (!replacesAll) return {string::f("Recording take %d again", recordingSlots[0] + 1), false};
		return {string::f("Recording %d of %d", recordingIndex + 1, (int) recordingSlots.size()), false};
	}
	if (!message.empty()) return {message, messageWarns};
	int layers = getLayers(), takes = count(current);
	if (takes == 0) return {string::f(layers == 1 ? "CAPTURE records %d take" : "CAPTURE records %d takes", layers), false};
	return {string::f(takes == 1 ? "%d take" : "%d takes", takes) + (current.saved ? ", saved" : ", not saved yet"), false};
}

////////////////////
// The patch
////////////////////

void CaptureModule::onReset(const ResetEvent& e) {
	Module::onReset(e);
	if (job == RUNNING) cancelRequested = true;
	setText(NAME_TEXT, "");
	setTakes(TakeSet()); // the menu can bring them back
	selectedPad = 0;
	folder = defaultFolder();
	silenceDb = -60;
	longestSeconds = 10;
	softestVolts = capture::SOFTEST_VOLTS;
	say("");
}

json_t* CaptureModule::dataToJson() {
	json_t* root = json_object();
	json_object_set_new(root, "name", json_string(getText(NAME_TEXT).c_str()));
	if (folder != defaultFolder()) json_object_set_new(root, "folder", json_string(folder.c_str()));
	json_object_set_new(root, "selectedPad", json_integer(selectedPad));
	json_object_set_new(root, "silenceDb", json_integer(silenceDb));
	json_object_set_new(root, "longestSeconds", json_integer(longestSeconds));
	json_object_set_new(root, "softestVolts", json_real(softestVolts));
	json_t* velocities = json_array();
	for (const TakePtr& take : getTakes()) json_array_append_new(velocities, json_real(take->velocity));
	json_object_set_new(root, "velocities", velocities);
	json_object_set_new(root, "takesByVelocity", json_boolean(current.mode == VELOCITY));
	json_object_set_new(root, "saved", json_boolean(current.saved));
	json_object_set_new(root, "savedIn", json_string(current.savedIn.c_str()));
	json_object_set_new(root, "savedName", json_string(current.savedName.c_str()));
	json_object_set_new(root, "savedAs", json_string(current.savedAs.c_str()));
	return root;
}

void CaptureModule::dataFromJson(json_t* root) {
	json_t *name = json_object_get(root, "name"), *path = json_object_get(root, "folder");
	if (json_is_string(name)) setText(NAME_TEXT, json_string_value(name));
	folder = json_is_string(path) ? json_string_value(path) : defaultFolder();
	int pad = json_integer_value(json_object_get(root, "selectedPad"));
	selectedPad = pad >= 0 && pad < SLOTS ? pad : 0;
	int db = json_integer_value(json_object_get(root, "silenceDb")), seconds = json_integer_value(json_object_get(root, "longestSeconds"));
	for (int choice : SILENCE_DB)
		if (db == choice) silenceDb = db;
	for (int choice : LONGEST_SECONDS)
		if (seconds == choice) longestSeconds = seconds;
	float volts = json_number_value(json_object_get(root, "softestVolts"));
	for (float choice : SOFTEST_VOLTS)
		if (std::fabs(volts - choice) < 0.01f) softestVolts = choice;
	savedVelocities.clear();
	json_t* velocities = json_object_get(root, "velocities");
	for (size_t i = 0; i < json_array_size(velocities); i++) savedVelocities.push_back(math::clamp((float) json_number_value(json_array_get(velocities, i)), 0.f, HARDEST_VOLTS));
	// Of the takes that onAdd() is about to load. A preset has none.
	if (!count(current)) {
		current.saved = json_is_true(json_object_get(root, "saved"));
		auto getString = [&](const char* key) {
			json_t* value = json_object_get(root, key);
			return std::string(json_is_string(value) ? json_string_value(value) : "");
		};
		current.savedIn = getString("savedIn");
		current.savedName = getString("savedName");
		current.savedAs = getString("savedAs");
		// Version 2.4.0 didn't save this. The panel's mode is the best guess.
		json_t* byVelocity = json_object_get(root, "takesByVelocity");
		current.mode = byVelocity ? (json_is_true(byVelocity) ? VELOCITY : VARIATION) : getMode();
	}
}

std::string CaptureModule::storagePath(int slot) {
	return system::join(getPatchStorageDirectory(), string::f("take-%d.wav", slot + 1));
}

void CaptureModule::storeTakes() {
	createPatchStorageDirectory();
	bool written = true;
	for (int i = 0; i < SLOTS; i++) {
		if (current.takes[i]) written &= writeWav(storagePath(i), *current.takes[i], WavFormat::FLOAT_32, 1.f);
		else system::remove(storagePath(i));
	}
	storageDirty = storageFailed = !written;
	if (!written) say("Couldn't keep the takes in the patch", true);
}

void CaptureModule::onSave(const SaveEvent& e) {
	if (storageDirty) storeTakes(); // another try, if it failed before
}

void CaptureModule::onAdd(const AddEvent& e) {
	if (!count(current)) loadTakes();
	sendPads(); // TRIG IN and MIDI have to work even if the panel is never shown
}

void CaptureModule::loadTakes() {
	std::shared_ptr<Take> loaded[SLOTS];
	int total = 0;
	for (int i = 0; i < SLOTS; i++) {
		auto take = std::make_shared<Take>();
		if (!system::isFile(storagePath(i)) || !readWav(storagePath(i), *take)) continue;
		loaded[i] = take;
		total++;
	}
	for (int i = 0, n = 0; i < SLOTS; i++) {
		if (!loaded[i]) continue;
		if (n < (int) savedVelocities.size()) loaded[i]->velocity = savedVelocities[n];
		// Version 2.4.0 saved no velocities, and went from the hardest to the softest.
		else if (getMode() == VELOCITY) loaded[i]->velocity = velocityOf(total - 1 - n, total, softestVolts);
		current.takes[i] = loaded[i];
		n++;
	}
}
