// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "DrumCvPresets.hpp"
#include <map>
#include <memory>
#include <rack.hpp>

using namespace rack;

extern Plugin* pluginInstance;

namespace drumcv {

////////////////////
// JSON
////////////////////

std::string shortLabel(const std::string& label) {
	return label.substr(0, string::UTF8CodepointPos(label, LABEL_LENGTH));
}

json_t* columnsToJson(const Columns& columns) {
	json_t* list = json_array();
	for (const Column& c : columns)
		json_array_append_new(list, json_pack("{s:s, s:f, s:f, s:b}",
			"label", c.label.c_str(), "low", c.range.low, "high", c.range.high, "used", c.used));
	return list;
}

bool columnsFromJson(json_t* list, Columns& columns) {
	if (!json_is_array(list) || json_array_size(list) > COLUMNS) return false;
	Columns found;
	for (Column& c : found) c.used = false;
	for (size_t i = 0; i < json_array_size(list); i++) {
		json_t* item = json_array_get(list, i);
		json_t *label = json_object_get(item, "label"), *low = json_object_get(item, "low"), *high = json_object_get(item, "high");
		if (!json_is_string(label) || !json_is_number(low) || !json_is_number(high)) return false;
		Column& c = found[i];
		c.label = shortLabel(json_string_value(label));
		c.range = Range(json_number_value(low), json_number_value(high));
		c.used = !json_is_false(json_object_get(item, "used"));
		if (!c.range.isValid()) return false;
	}
	columns = found;
	return true;
}

/** The labels the user gave to a factory module, by column. */
typedef std::map<int, std::string> ChangedLabels;

static json_t* labelsToJson(const ChangedLabels& labels) {
	json_t* list = json_array();
	for (int c = 0; c < COLUMNS; c++) {
		auto label = labels.find(c);
		json_array_append_new(list, label == labels.end() ? json_null() : json_string(label->second.c_str()));
	}
	return list;
}

static bool labelsFromJson(json_t* list, ChangedLabels& labels) {
	if (!list) return true;
	if (!json_is_array(list) || json_array_size(list) > COLUMNS) return false;
	for (size_t i = 0; i < json_array_size(list); i++) {
		json_t* label = json_array_get(list, i);
		if (json_is_string(label)) labels[i] = shortLabel(json_string_value(label));
		else if (!json_is_null(label)) return false;
	}
	return true;
}

/** The notes the user gave to factory sounds, by the sound's name. */
typedef std::map<std::string, std::string> ChangedNotes;

static json_t* notesToJson(const ChangedNotes& notes) {
	json_t* root = json_object();
	for (const auto& note : notes) json_object_set_new(root, note.first.c_str(), json_string(note.second.c_str()));
	return root;
}

static bool notesFromJson(json_t* root, ChangedNotes& notes) {
	if (!root) return true;
	if (!json_is_object(root)) return false;
	const char* sound;
	json_t* note;
	json_object_foreach(root, sound, note) {
		if (!json_is_string(note)) return false;
		notes[sound] = json_string_value(note);
	}
	return true;
}

static json_t* numbersToJson(const Numbers& numbers) {
	json_t* list = json_array();
	for (float number : numbers) json_array_append_new(list, json_real(number));
	return list;
}

/** Fills as many as the list has. Returns false if it's something else. */
static bool numbersFromJson(json_t* list, Numbers& numbers) {
	if (!list) return true;
	if (!json_is_array(list) || json_array_size(list) > numbers.size()) return false;
	for (size_t i = 0; i < json_array_size(list); i++) {
		json_t* number = json_array_get(list, i);
		if (!json_is_number(number)) return false;
		numbers[i] = json_number_value(number);
	}
	return true;
}

static json_t* soundToJson(const SoundPreset& sound) {
	const Settings& s = sound.settings;
	return json_pack("{s:s, s:s, s:o, s:o, s:o, s:f, s:f}", "name", sound.name.c_str(), "note", sound.note.c_str(),
		"knobs", numbersToJson(s.volts), "velocity", numbersToJson(s.velocity), "variation", numbersToJson(s.variation),
		"trigger", s.trigger, "triggerVelocity", s.triggerVelocity);
}

static bool soundFromJson(json_t* root, SoundPreset& sound) {
	json_t *name = json_object_get(root, "name"), *note = json_object_get(root, "note");
	if (!json_is_string(name) || !json_string_length(name)) return false;
	sound.name = json_string_value(name);
	if (json_is_string(note)) sound.note = json_string_value(note);

	Settings& s = sound.settings;
	auto number = [&](const char* key, float& to) {
		json_t* value = json_object_get(root, key);
		if (json_is_number(value)) to = json_number_value(value);
		return !value || json_is_number(value);
	};
	return numbersFromJson(json_object_get(root, "knobs"), s.volts) && numbersFromJson(json_object_get(root, "velocity"), s.velocity)
		&& numbersFromJson(json_object_get(root, "variation"), s.variation)
		&& number("trigger", s.trigger) && number("triggerVelocity", s.triggerVelocity);
}

////////////////////
// Files
////////////////////

namespace {

/** One preset file, as it is on the disk. */
struct File {
	std::string path;
	ModulePreset preset;
	bool hasColumns = false;
	ChangedLabels labels;
	ChangedNotes notes;
	/** All that was read, for what this version doesn't know. */
	std::shared_ptr<json_t> original;

	/** Returns what is wrong with it, or nothing. */
	std::string read() {
		json_error_t error;
		json_t* root = json_load_file(path.c_str(), 0, &error);
		if (!root) return error.line > 0 ? string::f("mistake in line %d", error.line) : "can't be read";
		original.reset(root, [](json_t* root) { json_decref(root); });
		json_t *name = json_object_get(root, "module"), *columns = json_object_get(root, "columns");
		if (!json_is_string(name) || !json_string_length(name)) return "no module name";
		preset.name = json_string_value(name);
		hasColumns = columns;
		if (hasColumns && !columnsFromJson(columns, preset.columns)) return "bad columns";
		if (!labelsFromJson(json_object_get(root, "labels"), labels)) return "bad labels";
		if (!notesFromJson(json_object_get(root, "notes"), notes)) return "bad notes";
		size_t i;
		json_t* item;
		json_array_foreach(json_object_get(root, "sounds"), i, item) {
			SoundPreset sound;
			if (!soundFromJson(item, sound)) return string::f("bad sound %d", (int) i + 1);
			preset.sounds.push_back(sound);
		}
		return "";
	}

	std::vector<SoundPreset>::iterator findSound(const std::string& name) {
		return std::find_if(preset.sounds.begin(), preset.sounds.end(), [&](const SoundPreset& s) { return s.name == name; });
	}

	json_t* soundsToJson() const {
		json_t* list = json_array();
		for (const SoundPreset& sound : preset.sounds) {
			json_t* item = soundToJson(sound);
			size_t i;
			json_t* old;
			json_array_foreach(json_object_get(original.get(), "sounds"), i, old) {
				json_t* name = json_object_get(old, "name");
				if (json_is_string(name) && json_string_value(name) == sound.name) json_object_update_missing(item, old);
			}
			json_array_append_new(list, item);
		}
		return list;
	}

	json_t* allColumnsToJson() const {
		json_t* list = columnsToJson(preset.columns);
		size_t i;
		json_t* old;
		json_array_foreach(json_object_get(original.get(), "columns"), i, old)
			json_object_update_missing(json_array_get(list, i), old);
		return list;
	}

	/** Removes the file instead if nothing is left in it. */
	bool write() const {
		json_t* root = original ? json_copy(original.get()) : json_object();
		DEFER({ json_decref(root); });
		json_object_set_new(root, "module", json_string(preset.name.c_str()));
		for (const char* key : {"columns", "labels", "notes", "sounds"}) json_object_del(root, key);
		if (json_object_size(root) == 1 && !hasColumns && labels.empty() && notes.empty() && preset.sounds.empty())
			return !system::exists(path) || system::remove(path);
		if (hasColumns) json_object_set_new(root, "columns", allColumnsToJson());
		if (!labels.empty()) json_object_set_new(root, "labels", labelsToJson(labels));
		if (!notes.empty()) json_object_set_new(root, "notes", notesToJson(notes));
		json_object_set_new(root, "sounds", soundsToJson());
		// Written beside the old file first, so that a full disk can't spoil that.
		system::createDirectories(system::getDirectory(path));
		std::string temporary = path + ".tmp";
		return json_dump_file(root, temporary.c_str(), JSON_INDENT(2) | JSON_REAL_PRECISION(7)) == 0
			&& system::rename(temporary, path);
	}
};

std::vector<std::string> filesIn(const std::string& folder) {
	std::vector<std::string> paths;
	for (const std::string& path : system::getEntries(folder))
		if (system::getExtension(path) == ".json") paths.push_back(path);
	std::sort(paths.begin(), paths.end());
	return paths;
}

/** The user's files for a module. There may be several if they were copied there by
hand. The first one counts. */
std::vector<File> userFiles(const std::string& module) {
	std::vector<File> files;
	for (const std::string& path : filesIn(Library::userFolder())) {
		File file;
		file.path = path;
		if (file.read().empty() && file.preset.name == module) files.push_back(file);
	}
	return files;
}

/** The user's file for a module, or a new one that isn't on the disk yet. */
File userFile(const std::string& module) {
	std::vector<File> files = userFiles(module);
	if (!files.empty()) return files.front();
	std::string stem;
	for (char c : module) stem += std::isalnum((unsigned char) c) ? std::tolower((unsigned char) c) : '_';
	File file;
	file.preset.name = module;
	// Another module's file may have this name, or a broken one.
	for (int i = 1; file.path.empty() || system::exists(file.path); i++)
		file.path = system::join(Library::userFolder(), stem + (i > 1 ? string::f("_%d", i) : "") + ".json");
	return file;
}

} // namespace

////////////////////
// The library
////////////////////

const SoundPreset* ModulePreset::findSound(const std::string& name) const {
	for (const SoundPreset& sound : sounds)
		if (sound.name == name) return &sound;
	return nullptr;
}

const ModulePreset* Library::findModule(const std::string& name) const {
	for (const ModulePreset& module : modules)
		if (module.name == name) return &module;
	return nullptr;
}

std::string Library::factoryFolder() { return asset::plugin(pluginInstance, "res/drum-cv"); }

// Not in the plugin's own folder, which Rack replaces with every update.
std::string Library::userFolder() { return asset::user("Magpie/drum-cv"); }

std::string Library::deletedFolder() { return system::join(userFolder(), "deleted"); }

Library Library::load() {
	Library library;
	for (bool factory : {true, false})
		for (const std::string& path : filesIn(factory ? factoryFolder() : userFolder())) {
			File file;
			file.path = path;
			std::string problem = file.read();
			auto* known = const_cast<ModulePreset*>(library.findModule(file.preset.name));
			if (problem.empty() && !known && !file.hasColumns) problem = "its module is missing";
			if (!problem.empty()) {
				library.problems.push_back(system::getFilename(path) + ": " + problem);
				continue;
			}
			for (SoundPreset& sound : file.preset.sounds) {
				sound.factory = factory;
				if (factory) sound.factoryNote = sound.note;
			}
			if (!known) {
				file.preset.factory = factory;
				if (factory) file.preset.factoryLabels = labelsOf(file.preset.columns);
				library.modules.push_back(file.preset);
				continue;
			}
			if (known->factory)
				for (const auto& label : file.labels) known->columns[label.first].label = label.second;
			for (const SoundPreset& sound : file.preset.sounds)
				if (!known->findSound(sound.name)) known->sounds.push_back(sound);
			for (SoundPreset& sound : known->sounds) {
				auto note = file.notes.find(sound.name);
				if (!sound.factory || sound.noteChanged || note == file.notes.end()) continue;
				sound.note = note->second;
				sound.noteChanged = true;
			}
		}
	return library;
}

SaveResult saveModule(const std::string& name, const Columns& columns, bool replace) {
	if (name.empty()) return SaveResult::NO_NAME;
	Library library = Library::load();
	if (const ModulePreset* old = library.findModule(name)) {
		if (old->factory) return SaveResult::IS_FACTORY;
		if (!replace) return SaveResult::EXISTS;
	}
	File file = userFile(name); // keeps the sounds it has
	file.preset.columns = columns;
	file.hasColumns = true;
	return file.write() ? SaveResult::SAVED : SaveResult::FAILED;
}

SaveResult saveSound(const std::string& name, const Program& program, bool replace) {
	if (name.empty() || program.module.empty()) return SaveResult::NO_NAME;
	Library library = Library::load();
	const ModulePreset* module = library.findModule(program.module);
	if (const SoundPreset* old = module ? module->findSound(name) : nullptr) {
		if (old->factory) return SaveResult::IS_FACTORY;
		if (!replace) return SaveResult::EXISTS;
	}
	File file = userFile(program.module);
	if (!module) {
		file.preset.columns = program.columns;
		file.hasColumns = true;
	}
	SoundPreset sound;
	sound.name = name;
	sound.note = program.note;
	sound.settings = program.settings;
	auto old = file.findSound(name);
	if (old != file.preset.sounds.end()) *old = sound;
	else file.preset.sounds.push_back(sound);
	return file.write() ? SaveResult::SAVED : SaveResult::FAILED;
}

SaveResult saveLabels(const std::string& name, const Labels& labels) {
	Library library = Library::load();
	const ModulePreset* module = library.findModule(name);
	if (!module) return SaveResult::NO_NAME;
	if (labelsOf(module->columns) == labels) return SaveResult::SAVED;
	File file = userFile(name); // keeps the sounds it has
	if (module->factory) {
		file.labels.clear();
		for (int c = 0; c < COLUMNS; c++)
			if (labels[c] != module->factoryLabels[c]) file.labels[c] = labels[c];
	}
	else {
		file.preset.columns = module->columns;
		setLabels(file.preset.columns, labels);
		file.hasColumns = true;
	}
	if (file.write()) return SaveResult::SAVED;
	WARN("Drum CV couldn't save the knob names of %s to %s", name.c_str(), file.path.c_str());
	return SaveResult::FAILED;
}

SaveResult saveNote(const std::string& moduleName, const std::string& soundName, const std::string& note) {
	Library library = Library::load();
	const ModulePreset* module = library.findModule(moduleName);
	const SoundPreset* sound = module ? module->findSound(soundName) : nullptr;
	if (!sound) return SaveResult::NO_NAME;
	if (sound->note == note && !(sound->noteChanged && note == sound->factoryNote)) return SaveResult::SAVED;

	bool saved = true;
	if (sound->factory && note != sound->factoryNote) {
		File file = userFile(moduleName);
		file.notes[soundName] = note;
		saved = file.write();
	}
	else for (File& file : userFiles(moduleName)) {
		if (sound->factory) {
			if (file.notes.erase(soundName)) saved = file.write() && saved;
			continue;
		}
		auto own = file.findSound(soundName);
		if (own == file.preset.sounds.end()) continue;
		own->note = note;
		saved = file.write();
		break;
	}
	if (saved) return SaveResult::SAVED;
	WARN("Drum CV couldn't save the note of %s, %s to %s", moduleName.c_str(), soundName.c_str(), Library::userFolder().c_str());
	return SaveResult::FAILED;
}

////////////////////
// Deleting
////////////////////

SaveResult deleteModule(const std::string& name) {
	Library library = Library::load();
	const ModulePreset* module = library.findModule(name);
	if (!module) return SaveResult::NO_NAME;
	if (module->factory) return SaveResult::IS_FACTORY;
	const std::string folder = Library::deletedFolder();
	system::createDirectories(folder);
	bool moved = true;
	for (const File& file : userFiles(name)) {
		const std::string stem = system::getStem(file.path);
		std::string to;
		for (int i = 1; to.empty() || system::exists(to); i++)
			to = system::join(folder, stem + (i > 1 ? string::f("_%d", i) : "") + ".json");
		moved = system::rename(file.path, to) && moved;
	}
	return moved ? SaveResult::SAVED : SaveResult::FAILED;
}

SaveResult deleteSound(const std::string& moduleName, const std::string& name) {
	Library library = Library::load();
	const ModulePreset* module = library.findModule(moduleName);
	const SoundPreset* sound = module ? module->findSound(name) : nullptr;
	if (!sound) return SaveResult::NO_NAME;
	if (sound->factory) return SaveResult::IS_FACTORY;
	bool deleted = true;
	for (File& file : userFiles(moduleName)) {
		auto& sounds = file.preset.sounds;
		auto first = std::remove_if(sounds.begin(), sounds.end(), [&](const SoundPreset& s) { return s.name == name; });
		if (first == sounds.end()) continue;
		sounds.erase(first, sounds.end());
		deleted = file.write() && deleted;
	}
	return deleted ? SaveResult::SAVED : SaveResult::FAILED;
}

} // namespace drumcv
