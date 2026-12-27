// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
// Writes Capture's takes as WAV files into the folder for their kind of drum: a single
// one as a file, several in a new folder of their own.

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

enum class SaveResult { SAVED, ALREADY_SAVED, NO_NAME, NO_TAKES, FAILED };

/** The folder for a sound: the last part of the clean name that is a drum code,
such as ss for up-ss, or misc if there is none. */
std::string drumFolder(const std::string& cleanName);

/** Writes the takes into `folder`, each at a peak of -1 dB, and sets `savedAs` to what
it made there. Nothing that exists is changed, and a failure leaves no files behind.

It all goes into the sound's drumFolder(). A single take becomes a file:
ss/up-ss.wav, or ss/up-ss-2.wav and so on if that name is taken.

Several get a new folder. With the clean name and the next number, that is ss/up-ss-m-1
with up-ss-1-m-1.wav and so on (m for multi-sample), or ss/up-ss-v-1 with
up-ss-1-v-1.wav for takes that differ by velocity. A file and a folder never get the
same name, apart from .wav. */
SaveResult saveSound(const std::string& folder, const std::string& name, const std::vector<TakePtr>& takes, bool byVelocity, std::string& savedAs);

/** Where saveSound() put the files of `count` takes, in their order. `savedAs` is
what it set for this name and kind. */
std::vector<std::string> soundFiles(const std::string& folder, const std::string& name, const std::string& savedAs, int count, bool byVelocity);

} // namespace capture
