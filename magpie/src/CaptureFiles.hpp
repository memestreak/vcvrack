// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Writes Capture's takes: WAV files in one folder for each sound.

#include <memory>
#include <string>
#include <vector>
#include "CaptureCore.hpp"

namespace capture {

typedef std::shared_ptr<const Take> TakePtr;

enum class WavFormat {
	PCM_24, // for samplers. Full scale is 1.0
	FLOAT_32 // for our own use, exact
};

/** Writes the samples times `gain`. Returns false if it couldn't write all of it. */
bool writeWav(const std::string& path, const Take& take, WavFormat format, float gain);
/** Reads what writeWav() wrote. Returns false for anything else. */
bool readWav(const std::string& path, Take& take);

/** ~/Music/Magpie/one-shots */
std::string defaultFolder();
/** The name in the style of Magpie's samples, such as low_tom, which every system
accepts for a file. Empty if nothing is left. */
std::string cleanName(const std::string& name);

enum class SaveResult { SAVED, EXISTS, NO_NAME, NO_TAKES, FAILED };

/** Writes <folder>/<name>/<name>-1.wav and so on, or <name>-v-1.wav for takes that
differ by velocity, with the clean name, each at a peak of -1 dB. Older takes of
this name and kind are replaced only if told to. Any other files in the folder are
kept, such as the takes of the other kind. If something fails, the older sound stays as it was. */
SaveResult saveSound(const std::string& folder, const std::string& name, const std::vector<TakePtr>& takes, bool byVelocity, bool replace);

} // namespace capture
