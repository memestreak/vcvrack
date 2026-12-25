// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Drum CV's presets: drum modules, and the sounds of each. The factory ones are
// in res/drum-cv, the user's own in Rack's user folder. Each file is a module:
//
//   {
//     "module": "SSF Entity Ultra-Perc",
//     "columns": [{"label": "HARM", "low": 0, "high": 10}, ...],
//     "sounds": [{
//       "name": "Snare", "note": "...",
//       "knobs": [3, ...], "velocity": [2, ...], "variation": [0.1, ...]
//     }]
//   }
//
// The numbers of a sound are volts, as in Settings. Those left out are 0.
// A column that is left out is unused. Sounds saved up to version 2.5.4 also have a
// "trigger" and a "triggerVelocity", which do nothing now.
//
// A user's file for a factory module has no "columns". It has the user's "sounds",
// the names of the knobs if the user changed any, null for each factory name, and
// the notes that the user changed, by the factory sound they belong to:
//
//   "labels": [null, null, "TONE", null, null, null, null, null, null, null],
//   "notes": {"Snare": "..."}
//
// Saving keeps whatever else is in a file. One with nothing left but its "module" is
// removed. The files of deleted modules are moved to the folder "deleted".

#include <string>
#include <vector>
#include <jansson.h>
#include "DrumCvCore.hpp"

namespace drumcv {

struct SoundPreset {
	/** The note is the user's own if they changed it. */
	std::string name, note;
	Settings settings;
	bool factory = false;
	/** Of a factory sound: the note it came with, and whether the user changed it. */
	std::string factoryNote;
	bool noteChanged = false;
};

struct ModulePreset {
	std::string name;
	/** With the user's own labels. */
	Columns columns;
	/** Of a factory module: the labels it came with. */
	Labels factoryLabels;
	/** The factory's first, then the user's. */
	std::vector<SoundPreset> sounds;
	bool factory = false;

	const SoundPreset* findSound(const std::string& name) const;
};

enum class SaveResult { SAVED, EXISTS, IS_FACTORY, NO_NAME, FAILED };

struct Library {
	std::vector<ModulePreset> modules;
	/** What is wrong with each file that couldn't be used. */
	std::vector<std::string> problems;

	static std::string factoryFolder();
	static std::string userFolder();
	/** Where the files of deleted modules are. Nothing reads them there. */
	static std::string deletedFolder();
	/** Reads every preset file there is now. */
	static Library load();
	const ModulePreset* findModule(const std::string& name) const;
};

/** Both save the user's own presets only. Unless told to replace, they leave one
with the same name alone and return EXISTS. */
SaveResult saveModule(const std::string& name, const Columns& columns, bool replace);
/** Saves a program as a sound of its module, and the module too if there is no
preset of it on this computer. */
SaveResult saveSound(const std::string& name, const Program& program, bool replace);
/** Changes the labels of a module, the factory's too. Returns NO_NAME if there is no
such module on this computer. */
SaveResult saveLabels(const std::string& module, const Labels& labels);
/** Changes only the note of a sound, the factory's too. Returns NO_NAME if there is
no such sound on this computer. */
SaveResult saveNote(const std::string& module, const std::string& sound, const std::string& note);

/** Both delete the user's own presets only, and return NO_NAME if there is none. A
module goes with its sounds, to deletedFolder(). */
SaveResult deleteModule(const std::string& name);
SaveResult deleteSound(const std::string& module, const std::string& name);

/** As much of a label as fits. */
std::string shortLabel(const std::string& label);

json_t* columnsToJson(const Columns& columns);
/** Returns false, and changes nothing, if they make no sense. */
bool columnsFromJson(json_t* list, Columns& columns);

} // namespace drumcv
