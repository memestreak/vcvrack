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
//       "knobs": [3, ...], "velocity": [2, ...], "variation": [0.1, ...],
//       "trigger": 8, "triggerVelocity": 2
//     }]
//   }
//
// The numbers of a sound are volts, as in Settings. Those left out are 0, and a
// "trigger" left out is 5. A column that is left out is unused.
//
// A user's file for a factory module has no "columns". It has the user's "sounds",
// and the names of the knobs if the user changed any, null for each factory name:
//
//   "labels": [null, null, "TONE", null, null, null, null, null, null, null]

#include <string>
#include <vector>
#include <jansson.h>
#include "DrumCvCore.hpp"

namespace drumcv {

struct SoundPreset {
	std::string name, note;
	Settings settings;
	bool factory = false;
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

/** As much of a label as fits. */
std::string shortLabel(const std::string& label);

json_t* columnsToJson(const Columns& columns);
/** Returns false, and changes nothing, if they make no sense. */
bool columnsFromJson(json_t* list, Columns& columns);

} // namespace drumcv
