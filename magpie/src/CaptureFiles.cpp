// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "CaptureFiles.hpp"
#include <cstring>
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

/** What comes before a take's number. */
static std::string takePrefix(const std::string& name, bool byVelocity) {
	return name + (byVelocity ? "-v-" : "-");
}

/** Whether a file is one that saveSound() writes for this clean name and kind. The
names of version 2.4.0, with a space before the number, are not. */
static bool isTakeOf(const std::string& path, const std::string& name, bool byVelocity) {
	std::string file = string::lowercase(system::getFilename(path)), prefix = takePrefix(name, byVelocity);
	if (file.compare(0, prefix.size(), prefix)) return false;
	std::string rest = file.substr(prefix.size());
	size_t digits = rest.find_first_not_of("0123456789");
	return digits != std::string::npos && digits > 0 && rest.substr(digits) == ".wav";
}

SaveResult saveSound(const std::string& folder, const std::string& rawName, const std::vector<TakePtr>& takes, bool byVelocity, bool replace) {
	const float PEAK = std::pow(10.f, -1 / 20.f);
	std::string name = cleanName(rawName);
	if (name.empty()) return SaveResult::NO_NAME;
	if (takes.empty()) return SaveResult::NO_TAKES;
	std::string target = system::join(folder, name), incoming = system::join(folder, "." + name + ".new"), outgoing = system::join(folder, "." + name + ".old");
	// Left by a crash in the last lines below. It may be the only copy of a sound.
	if (system::exists(outgoing)) {
		if (system::exists(target)) system::removeRecursively(outgoing);
		else if (!system::rename(outgoing, target)) return SaveResult::FAILED;
	}
	std::vector<std::string> others;
	bool taken = false;
	for (const std::string& path : system::getEntries(target)) {
		if (isTakeOf(path, name, byVelocity)) taken = true;
		else others.push_back(path);
	}
	if (taken && !replace) return SaveResult::EXISTS;
	if (system::exists(target) && !system::isDirectory(target)) return SaveResult::FAILED;

	system::removeRecursively(incoming);
	auto giveUp = [&]() {
		system::removeRecursively(incoming);
		return SaveResult::FAILED;
	};
	if (!system::createDirectories(incoming)) return giveUp();
	for (size_t i = 0; i < takes.size(); i++) {
		const Take& take = *takes[i];
		std::string path = system::join(incoming, takePrefix(name, byVelocity) + string::f("%d.wav", int(i) + 1));
		if (!writeWav(path, take, WavFormat::PCM_24, take.peak > 0 ? PEAK / take.peak : 0)) return giveUp();
	}
	for (const std::string& path : others)
		if (!system::copy(path, system::join(incoming, system::getFilename(path)))) return giveUp();

	// Everything is written, so only the names are left to change.
	bool existed = system::exists(target);
	if (existed && !system::rename(target, outgoing)) return giveUp();
	if (!system::rename(incoming, target)) {
		if (existed) system::rename(outgoing, target);
		return giveUp();
	}
	if (existed) system::removeRecursively(outgoing);
	return SaveResult::SAVED;
}

} // namespace capture
