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

/** ~/Music/Magpie/One-Shots */
std::string defaultFolder();
/** The name in the style of Magpie's samples, such as low_tom, which every system
accepts for a file. Empty if nothing is left. */
std::string cleanName(const std::string& name);

enum class SaveResult { SAVED, EXISTS, NO_NAME, NO_TAKES, FAILED };

/** Writes <folder>/<name>/<name>_1.wav and so on, with the clean name, each at a peak of -1 dB. Files of
an older sound with this name are replaced only if told to, and any others in its
folder are kept. If something fails, the older sound stays as it was. */
SaveResult saveSound(const std::string& folder, const std::string& name, const std::vector<TakePtr>& takes, bool replace);

} // namespace capture
