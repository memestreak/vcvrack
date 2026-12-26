// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include <array>
#include <atomic>
#include <rack.hpp>
#include "CaptureCore.hpp"
#include "CaptureFiles.hpp"
#include "TextModule.hpp"

/** The engine side of Capture, and its takes.

The audio thread only fills memory that is already there, and reads takes that
never change. Everything else happens on Rack's main thread: the public functions
below are for that thread, and update() has to be called there now and then. */
struct CaptureModule : TextModule {
	// Patches save knobs and cables by these numbers, so new ones go at the end.
	enum ParamId {
		LAYERS_PARAM, MODE_PARAM,
		/** One for each pad. The mouse doesn't use them: they are for mapping to MIDI. */
		PAD_PARAM,
		PARAMS_LEN = PAD_PARAM + capture::SLOTS
	};
	enum InputId { LEFT_INPUT, RIGHT_INPUT, TRIG_INPUT, INPUTS_LEN };
	enum OutputId { TRIG_OUTPUT, VELOCITY_OUTPUT, LEFT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };
	enum TextId { NAME_TEXT, TEXTS_LEN };
	/** What makes the takes differ. In VARIATION, which the panel calls DRIFT, every hit is at full velocity. */
	enum Mode { VARIATION, VELOCITY };
	static constexpr const char* UNNAMED = "untitled";
	static constexpr int SILENCE_DB[5] = {-80, -70, -60, -50, -40};
	static constexpr int LONGEST_SECONDS[5] = {2, 5, 10, 20, 30};
	static constexpr float SOFTEST_VOLTS[6] = {0.1f, 0.5f, 1.f, 2.f, 3.f, 5.f};

	CaptureModule();
	~CaptureModule();
	void process(const ProcessArgs& args) override;
	void processBypass(const ProcessArgs& args) override;
	void onSampleRateChange(const SampleRateChangeEvent& e) override;
	void onReset(const ResetEvent& e) override;
	void onAdd(const AddEvent& e) override;
	void onSave(const SaveEvent& e) override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* root) override;

	int getLayers();
	Mode getMode();
	/** Each of these is one undo step. */
	void setLayers(int layers);
	void setMode(Mode mode);

	/** Records a new set, or cancels the recording that is going on. */
	void pressCapture();
	/** Records one take again at its own velocity, and leaves the others. */
	void retake(int slot);
	/** Hits the drum as CAPTURE would for this slot, without recording it. Does nothing
	for a slot that the next recording leaves empty. */
	void hitSlot(int slot);
	bool isRecording() const { return job != IDLE; }
	/** Whether the recording replaces all takes, and not only one. */
	bool isReplacingAll() const { return isRecording() && replacesAll; }
	/** The slot being recorded, played or hit, or -1. */
	int activeSlot() const;

	void playTake(int slot);
	/** Selects a pad and plays its take. Without any takes it hits the drum instead, as
	the next recording will. An empty pad beside takes does nothing: the hit would sound
	like the take that was removed from it. */
	void clickPad(int slot);
	/** The pad clicked or played last, which TRIG IN plays. */
	int getSelectedPad() const { return selectedPad; }
	/** Plays all takes in order, or stops that. */
	void pressPlayAll();
	bool isPlayingAll() const { return playingAll && playingSlot >= 0; }

	/** Removes the takes from the panel. Saved files stay, and bringBack() undoes it. */
	void clear();
	/** Removes only the takes in these slots, and leaves the others where they are. The
	rest is as for clear(). */
	void removeTakes(const std::vector<int>& slots);
	/** Swaps the takes with those before them. */
	void bringBack();
	bool hasPrevious() const { return count(previous) > 0; }

	capture::TakePtr getTake(int slot) const { return current.takes[slot]; }
	/** The take to show in this slot: during a recording, the new one as soon as it is
	there. The others are still the ones from before. */
	capture::TakePtr getShownTake(int slot) const;
	/** How many slots, from the first, show a take of the recording that is going on. */
	int countNewTakes() const { return isReplacingAll() ? newTakes.size() : 0; }
	/** All takes there are. The number of layers is only for the next recording. */
	std::vector<capture::TakePtr> getTakes();
	/** Saves the takes as a new sound, unless they are saved with this name already. */
	capture::SaveResult save();
	/** The files of the takes in these slots, for dragging them to another program.
	The sound is saved first if it isn't yet, since that program may use the files where
	they are. Without a name it is called UNNAMED. Empty if there are none. */
	std::vector<std::string> getFiles(const std::vector<int>& slots);

	const std::string& getFolder() const { return folder; }
	void setFolder(const std::string& path) { folder = path; }
	int getSilenceDb() const { return silenceDb; }
	void setSilenceDb(int db) { silenceDb = db; }
	int getLongestSeconds() const { return longestSeconds; }
	void setLongestSeconds(int seconds) { longestSeconds = seconds; }
	/** What VEL sends for the first take in VELOCITY. */
	float getSoftestVolts() const { return softestVolts; }
	void setSoftestVolts(float volts) { softestVolts = volts; }

	/** Takes in finished recordings, puts new takes into the patch's storage, and
	frees what nothing uses any more. */
	void update();
	struct StatusLine {
		std::string text;
		bool warns;
	};
	StatusLine getStatus();

protected:
	std::string textEditName(int id) const override { return "edit sound name"; }

private:
	struct TakeSet {
		std::array<capture::TakePtr, capture::SLOTS> takes;
		/** What they differ by. The panel's mode is for the next recording. */
		Mode mode = VARIATION;
		bool saved = false;
		/** Where they were saved last: the folder set in the menu then, the clean
		name, and the sound's own folder, or a single take's file with the folder
		it is in. Empty in patches from before 2.4.8. */
		std::string savedIn, savedName, savedAs;
	};
	/** Who may touch `recorder`: the audio thread while RUNNING, else the main one. */
	enum Job { IDLE, RUNNING, DONE, NO_SOUND, CANCELED };

	static int count(const TakeSet& set);
	/** Whether saving would only make a copy of a sound that is still there. */
	bool isAlreadySaved(const std::string& name);
	/** The files of the current takes, as saved last. */
	std::vector<std::string> savedFiles();
	/** Saves a new copy, whether there is one or not. */
	capture::SaveResult saveNew(const std::string& name);
	/** What a pad plays, as the audio thread knows it: a take, or a hit without one. */
	struct Pad {
		bool used = false; // see isPadUsed()
		const capture::Take* take = nullptr;
		float velocity = capture::HARDEST_VOLTS;
		bool operator==(const Pad& other) const { return used == other.used && take == other.take && velocity == other.velocity; }
	};
	/** For the audio thread: something to play now, or what a pad plays from now on. */
	struct Message {
		capture::Playlist list;
		int slot; // the pad's, or -1
		Pad pad;
	};

	// The audio thread's.
	void receiveMessages();
	/** Does what clickPad() does. */
	void playPad(int slot);
	void run(const ProcessArgs& args);

	void setParam(int param, float value, const std::string& name);
	/** What VEL sends for this slot in the next recording. */
	float nextVelocity(int slot);
	void startRecording(const std::vector<int>& slots, const std::vector<float>& velocities, bool replacesAll);
	/** Takes in the hits up to this one. The audio thread must be done with them. */
	void takeInHits(int end);
	void finishRecording();
	void setTakes(const TakeSet& next);
	/** Returns false if the audio thread isn't taking any. */
	bool send(const capture::Playlist& list);
	bool send(const Message& message);
	/** Whether a click on this pad does something. */
	bool isPadUsed(int slot) { return current.takes[slot] || (!count(current) && slot < getLayers()); }
	/** Tells the audio thread what the pads play, where that changed. Returns false if it
	isn't taking all the messages. */
	bool sendPads();
	void freeUnused();
	void say(const std::string& text, bool warns = false);
	std::string storagePath(int slot);
	/** The patch's storage has to get these takes. */
	void markForStorage() { storageDirty = true, storageFailed = false; }
	void storeTakes();
	void loadTakes();

	TakeSet current, previous;
	/** Both threads select pads. */
	std::atomic<int> selectedPad{0};
	std::string message;
	bool messageWarns = false;
	std::string folder;
	int silenceDb = -60, longestSeconds = 10;
	float softestVolts = capture::SOFTEST_VOLTS;
	/** From the patch, for the takes that onAdd() loads. */
	std::vector<float> savedVelocities;
	/** The current takes aren't in the patch's storage yet, and writing them failed. */
	bool storageDirty = false, storageFailed = false;

	capture::Recorder recorder;
	std::vector<int> recordingSlots;
	/** Finished takes of the recording that is going on, in the order of recordingSlots. */
	std::vector<capture::TakePtr> newTakes;
	bool replacesAll = false;
	Mode recordingMode = VARIATION;
	/** VEL keeps the last hit's. */
	float velocityOut = capture::HARDEST_VOLTS;
	std::atomic<Job> job{IDLE};
	std::atomic<bool> cancelRequested{false};
	/** The hit being recorded. The recordings before it are the main thread's already. */
	std::atomic<int> recordingIndex{0};

	capture::TestHit testHit;
	/** A hit for the audio thread to start: its slot, or -1, and its velocity, set first. */
	std::atomic<int> requestedHit{-1};
	std::atomic<float> requestedVelocity{capture::HARDEST_VOLTS};

	capture::TakePlayer player;
	rack::dsp::SchmittTrigger padTrigger, padButtons[capture::SLOTS];
	/** The audio thread's, and what was sent to it last. */
	Pad pads[capture::SLOTS], sentPads[capture::SLOTS];
	rack::dsp::RingBuffer<Message, 64> messages;
	/** Messages sent, and picked up by the audio thread. */
	int sent = 0;
	std::atomic<int> received{0};
	/** The slot being played or hit, or -1. */
	std::atomic<int> playingSlot{-1};
	std::atomic<bool> playingAll{false};
	/** Takes that a message may still point to, until the audio thread has picked
	up the one numbered `until`. */
	struct Unused {
		capture::TakePtr take;
		int until;
	};
	std::vector<Unused> unused;
};
