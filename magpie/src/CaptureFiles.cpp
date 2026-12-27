// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "CaptureFiles.hpp"
#include <cstring>
#include <set>
#include <rack.hpp>

using namespace rack;

namespace capture {

////////////////////
// WAV
////////////////////

static const int HEADER_BYTES = 44;
static const int PCM_CODE = 1, FLOAT_CODE = 3;

static void put(std::vector<uint8_t>& bytes, uint32_t value, int count) {
	for (int i = 0; i < count; i++) bytes.push_back(value >> (8 * i));
}
static void put(std::vector<uint8_t>& bytes, const char* text) {
	while (*text) bytes.push_back(*text++);
}
static uint32_t get(const uint8_t* bytes, int count) {
	uint32_t value = 0;
	for (int i = 0; i < count; i++) value |= uint32_t(bytes[i]) << (8 * i);
	return value;
}

bool writeWav(const std::string& path, const Take& take, WavFormat format, float gain) {
	bool pcm = format == WavFormat::PCM_24;
	int width = pcm ? 3 : 4;
	uint32_t size = take.samples.size() * width, rate = std::lround(take.rate);
	std::vector<uint8_t> bytes;
	bytes.reserve(HEADER_BYTES + size + 1);
	put(bytes, "RIFF");
	put(bytes, HEADER_BYTES - 8 + size + size % 2, 4);
	put(bytes, "WAVEfmt ");
	put(bytes, 16, 4);
	put(bytes, pcm ? PCM_CODE : FLOAT_CODE, 2);
	put(bytes, take.channels, 2);
	put(bytes, rate, 4);
	put(bytes, rate * take.channels * width, 4);
	put(bytes, take.channels * width, 2);
	put(bytes, 8 * width, 2);
	put(bytes, "data");
	put(bytes, size, 4);
	for (float sample : take.samples) {
		sample *= gain;
		uint32_t bits;
		if (pcm) bits = std::lround(math::clamp(sample, -1.f, 1.f) * 0x7fffff);
		else std::memcpy(&bits, &sample, 4);
		put(bytes, bits, width);
	}
	if (size % 2) bytes.push_back(0);

	FILE* file = std::fopen(path.c_str(), "wb");
	if (!file) return false;
	bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
	return std::fclose(file) == 0 && written;
}

bool readWav(const std::string& path, Take& take) {
	FILE* file = std::fopen(path.c_str(), "rb");
	if (!file) return false;
	std::vector<uint8_t> bytes;
	uint8_t block[4096];
	while (size_t n = std::fread(block, 1, sizeof block, file)) bytes.insert(bytes.end(), block, block + n);
	std::fclose(file);

	if (bytes.size() < size_t(HEADER_BYTES) || std::memcmp(&bytes[0], "RIFF", 4) || std::memcmp(&bytes[8], "WAVEfmt ", 8) || std::memcmp(&bytes[36], "data", 4)) return false;
	int code = get(&bytes[20], 2), channels = get(&bytes[22], 2), bits = get(&bytes[34], 2), width = bits / 8;
	size_t size = get(&bytes[40], 4);
	bool pcm = code == PCM_CODE && bits == 24;
	if ((!pcm && !(code == FLOAT_CODE && bits == 32)) || channels < 1 || channels > 2) return false;
	if (!size || size % (width * channels) || bytes.size() < HEADER_BYTES + size) return false;
	take = Take();
	take.channels = channels;
	take.rate = get(&bytes[24], 4);
	if (take.rate <= 0) return false;
	for (size_t i = 0; i < size; i += width) {
		uint32_t value = get(&bytes[HEADER_BYTES + i], width);
		float sample;
		if (pcm) sample = (int32_t(value << 8) >> 8) / float(0x7fffff);
		else std::memcpy(&sample, &value, 4);
		if (!std::isfinite(sample)) return false;
		take.samples.push_back(sample);
	}
	take.measure();
	return true;
}

////////////////////
// Folders and names
////////////////////

std::string defaultFolder() {
#if defined ARCH_WIN
	const char* home = std::getenv("USERPROFILE");
#else
	const char* home = std::getenv("HOME");
#endif
	return system::join(home ? home : asset::userDir, "Music", "Magpie", "one-shots");
}

std::string cleanName(const std::string& name) {
	const size_t LONGEST = 60;
	std::string clean;
	for (char c : name) clean += (unsigned char) c < 32 || c == 127 || std::strchr("/\\:*?\"<>|", c) ? ' ' : c;
	clean = clean.substr(0, string::UTF8CodepointPos(clean, LONGEST));
	// A dot at the start hides a file, and Windows drops dots and spaces at the end.
	size_t first = clean.find_first_not_of(" ."), last = clean.find_last_not_of(" .");
	if (first == std::string::npos) return "";
	clean = string::lowercase(clean.substr(first, last - first + 1));
	// One underscore for each space, or several.
	std::string joined;
	for (char c : clean) {
		if (c == ' ') c = '_';
		if (c != '_' || joined.empty() || joined.back() != '_') joined += c;
	}
	clean = joined;
	// Names that Windows keeps for itself.
	bool numbered = clean.size() == 4 && (clean.substr(0, 3) == "com" || clean.substr(0, 3) == "lpt") && std::isdigit((unsigned char) clean[3]);
	if (numbered || clean == "con" || clean == "prn" || clean == "aux" || clean == "nul") clean += "_";
	return clean;
}

std::string drumFolder(const std::string& cleanName) {
	static const std::set<std::string> CODES = {
		"bd", // kick drum
		"sd", // snare
		"ss", // side stick or rimshot
		"cp", // clap
		"lt", "mt", "ht", // low, mid and high tom
		"ch", "oh", // closed and open hat
		"cy", // cymbal
		"pc", // percussion
	};
	std::string found = "misc", part;
	for (char c : cleanName + "-") {
		if (c != '-' && c != '_') {
			part += c;
			continue;
		}
		if (CODES.count(part)) found = part;
		part.clear();
	}
	return found;
}

/** What comes before a number, for each kind of set: velocity or multi-sample. */
static std::string numberPrefix(const std::string& name, bool byVelocity) {
	return name + (byVelocity ? "-v-" : "-m-");
}

/** The number in a name that is only the prefix and digits, or 0. */
static int numberAfter(const std::string& prefix, const std::string& name) {
	const size_t MOST_DIGITS = 9; // more wouldn't fit in an int, and aren't ours
	if (name.compare(0, prefix.size(), prefix)) return 0;
	std::string digits = name.substr(prefix.size());
	if (digits.empty() || digits.size() > MOST_DIGITS || digits.find_first_not_of("0123456789") != std::string::npos) return 0;
	return std::atoi(digits.c_str());
}

static const std::string EXTENSION = ".wav";

/** What the folder for a kind of drum holds, in lower case. */
struct Contents {
	std::set<std::string> folders, files; // sets of takes, and single ones without .wav
	std::set<std::string> others;

	explicit Contents(const std::string& folder) {
		for (const std::string& path : system::getEntries(folder)) {
			std::string name = string::lowercase(system::getFilename(path));
			if (system::isDirectory(path)) folders.insert(name);
			else if (name.size() > EXTENSION.size() && string::endsWith(name, EXTENSION)) files.insert(name.substr(0, name.size() - EXTENSION.size()));
			else others.insert(name);
		}
	}
	bool has(const std::string& name) const {
		return folders.count(name) || files.count(name) || others.count(name);
	}
};

/** One more than the highest number with this prefix. */
static int numberAfterAll(const std::set<std::string>& names, const std::string& prefix) {
	int highest = 0;
	for (const std::string& name : names) highest = std::max(highest, numberAfter(prefix, name));
	return highest + 1;
}

/** The number for a new set of takes: one more than the last set's, or the next one
that neither a single take nor anything else has. */
static int nextNumber(const std::string& folder, const std::string& prefix) {
	Contents contents(folder);
	int number = numberAfterAll(contents.folders, prefix);
	while (contents.has(prefix + std::to_string(number)) || system::exists(system::join(folder, prefix + std::to_string(number)))) number++;
	return number;
}

/** A take's file, such as kick-2-m-1.wav or kick-2-v-1.wav. `take` counts from 0. */
static std::string fileName(const std::string& name, const std::string& number, bool byVelocity, int take) {
	return numberPrefix(name + "-" + number, byVelocity) + std::to_string(take + 1) + ".wav";
}

std::vector<std::string> soundFiles(const std::string& folder, const std::string& rawName, const std::string& savedAs, int count, bool byVelocity) {
	std::string name = cleanName(rawName), prefix = numberPrefix(name, byVelocity);
	std::vector<std::string> paths;
	if (count == 1) return {system::join(folder, savedAs)};
	// Up to 2.5.36, sets were not in a drum's folder.
	std::string set = savedAs.substr(savedAs.rfind('/') + 1);
	if (set.compare(0, prefix.size(), prefix)) {
		// Up to 2.5.38, other sets than velocity had no letter: kick-2 with kick-2-1.wav.
		if (byVelocity || !numberAfter(name + "-", set)) return paths;
		for (int i = 0; i < count; i++) paths.push_back(system::join(folder, savedAs, set + "-" + std::to_string(i + 1) + ".wav"));
		return paths;
	}
	for (int i = 0; i < count; i++) paths.push_back(system::join(folder, savedAs, fileName(name, set.substr(prefix.size()), byVelocity, i)));
	return paths;
}

static const int SAVE_TRIES = 5;

/** Writes a take at the peak that every saved file has. */
static bool writeNormalized(const std::string& path, const Take& take) {
	const float PEAK = std::pow(10.f, -1 / 20.f);
	return writeWav(path, take, WavFormat::PCM_24, take.peak > 0 ? PEAK / take.peak : 0);
}

/** A file name that is free in `folder`: up-ss.wav, or else one more than the highest
number there is, such as up-ss-3.wav. It isn't the name of a set of takes either. */
static std::string freeFileName(const std::string& folder, const std::string& name) {
	Contents contents(folder);
	if (!contents.has(name) && !contents.has(name + EXTENSION)) return name + EXTENSION;
	const std::string prefix = name + "-";
	int number = std::max(2, numberAfterAll(contents.files, prefix)); // the first has no number
	while (contents.has(prefix + std::to_string(number))) number++;
	return prefix + std::to_string(number) + EXTENSION;
}

/** Creates an empty file. Returns false if there is something with that name. */
static bool reserveFile(const std::string& path) {
	FILE* file = std::fopen(path.c_str(), "wbx");
	return file && std::fclose(file) == 0;
}

/** Saves a single take in `folder`. `savedAs` becomes the file's name. */
static SaveResult saveSingle(const std::string& folder, const std::string& name, const Take& take, std::string& savedAs) {
	std::string incoming = system::join(folder, "." + name + ".new");
	system::removeRecursively(incoming); // a crash can leave one
	bool saved = false;
	if (writeNormalized(incoming, take)) {
		for (int i = 0; !saved && i < SAVE_TRIES; i++) {
			std::string file = freeFileName(folder, name), target = system::join(folder, file);
			// Renaming replaces a file, so this makes sure that it is only our own.
			if (!reserveFile(target)) continue;
			saved = system::rename(incoming, target);
			if (saved) savedAs = file;
			else system::remove(target);
		}
	}
	if (!saved) system::remove(incoming);
	return saved ? SaveResult::SAVED : SaveResult::FAILED;
}

/** Saves several takes in a new folder in `folder`. `savedAs` becomes its name. */
static SaveResult saveSet(const std::string& folder, const std::string& name, const std::vector<TakePtr>& takes, bool byVelocity, std::string& savedAs) {
	std::string prefix = numberPrefix(name, byVelocity), incoming = system::join(folder, "." + name + ".new");
	for (int i = 0; i < SAVE_TRIES; i++) {
		int number = nextNumber(folder, prefix);
		std::string set = prefix + std::to_string(number), target = system::join(folder, set);
		system::removeRecursively(incoming);
		bool written = system::createDirectories(incoming);
		for (size_t t = 0; written && t < takes.size(); t++) {
			written = writeNormalized(system::join(incoming, fileName(name, std::to_string(number), byVelocity, t)), *takes[t]);
		}
		// This fails if another program has put something there by now.
		if (written && system::rename(incoming, target)) {
			savedAs = set;
			return SaveResult::SAVED;
		}
		system::removeRecursively(incoming);
		if (!written || !system::exists(target)) break;
	}
	return SaveResult::FAILED;
}

SaveResult saveSound(const std::string& folder, const std::string& rawName, const std::vector<TakePtr>& takes, bool byVelocity, std::string& savedAs) {
	std::string name = cleanName(rawName);
	if (name.empty()) return SaveResult::NO_NAME;
	if (takes.empty()) return SaveResult::NO_TAKES;
	std::string drum = drumFolder(name), drumPath = system::join(folder, drum), made;
	system::createDirectories(drumPath); // false if it is there already
	if (!system::isDirectory(drumPath)) return SaveResult::FAILED;
	SaveResult result = takes.size() == 1 ? saveSingle(drumPath, name, *takes[0], made) : saveSet(drumPath, name, takes, byVelocity, made);
	if (result == SaveResult::SAVED) savedAs = drum + "/" + made;
	return result;
}

} // namespace capture
