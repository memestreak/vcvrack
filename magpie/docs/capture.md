# Capture

Records one to eight takes of a drum sound and saves them as one-shots for a
sampler. It plays the drum itself, so it works with hardware as well as with
sounds inside Rack.

![Capture](capture.png)

## Patching

- **TRIG IN** plays the selected pad, see [below](#playing-a-pad).
- **TRIG** and **VEL** go to the drum. For hardware, patch them to the
  trigger input and to VELOCITY on [Drum CV](drum-cv.md), and set both modules to DRIFT or both to
  VELOCITY.
- **AUDIO IN** is the drum's sound. With one cable, in L or R, the takes are mono.
- **AUDIO OUT** is that sound, and the takes when you play them.

The gray blocks mark the outputs.

## Recording

- **LAYERS** is how many takes to record next. Changing it leaves the takes you
  have.
- **VARIATION MODE** says how they differ. In **DRIFT** every hit is at 10 V. In
  **VELOCITY** they go up in even steps from 0.1 V for take 1 to 10 V for the
  last. If the softest
  takes can't be heard, raise the softest voltage in the right-click menu.
- **CAPTURE** listens to the noise for a moment, then plays and records each hit
  until it is silent. Pressing it again cancels. Each new take shows as soon as it is
  recorded. The ones from before are dim until then.

While there are no takes, click a slot to hear its hit before you record. It sends the
same trigger and velocity that **CAPTURE** would for that slot, and records nothing. Slots
past the number of **LAYERS** do nothing. Once there are takes, empty slots are silent. To
hear the hits again, press **CLEAR** first.

A new recording replaces the takes. **Bring back previous takes** in the
right-click menu swaps them back, until the next recording. A recording that is
canceled or hears nothing changes nothing.

**CLEAR** removes the takes, which leaves the slots empty. Sounds that you saved stay
where they are, and **Bring back previous takes** undoes it.

Every take starts 1 ms before its sound, however long the drum and the audio
interface took to answer. It ends when the sound has been below the silence level,
or close to the noise, for 0.3 seconds. The menu sets that level and the longest
length.

With the mouse on **CAPTURE**, **PLAY**, **CLEAR** or **SAVE**, a tooltip says what Capture
is doing or did last. A warning also shows by itself for a few seconds: no sound came in,
a take was clipped or cut off at the longest length, or saving failed. The right-click menu
shows the last message too.

## Playing a pad

- Click a pad to select it, which gives it a blue frame, and to play it. That plays
  its take, or hits the drum if there are no takes at all. An empty pad beside takes does
  nothing, so a take that you removed is silent.
- **Space** plays the selected pad again, with the mouse anywhere over the module,
  unless you are typing the name.
- A trigger at **TRIG IN** plays the selected pad the same way. During a recording
  neither does anything.
- The patch keeps the selected pad. It is pad 1 at first.

### From MIDI buttons

Each pad can be mapped to a button of a MIDI controller, which then does what a click
on the pad does. With stoermelder's MIDI-CAT:

1. Choose the controller in MIDI-CAT.
2. Click an empty line in MIDI-CAT, then click the pad, then press the button. (The click
   plays the pad too.)
3. A small colored square in the pad's corner shows that it is mapped. Do the same for the other pads.

The button should be momentary: it sends a note, or a CC that goes up when pressed and
back to 0 when released. How hard it is pressed makes no difference.

## Takes

- **PLAY** plays all takes in order.
- Right-click a take to record only that one again, at the velocity it had.
- Drag a take to another program to use it there, for example to Finder, Magpie or a
  track in REAPER. This works on a Mac.
- To drag several, choose them first. **Cmd**-click (Ctrl on Windows and
  Linux) chooses a take or leaves it out again, and **Shift**-click chooses everything from the take clicked
  last. Neither plays anything. A plain click on a take ends the choice.
- **Delete** (or Backspace) removes the chosen takes, which have a white frame. If none are
  chosen, it removes the take of the selected pad, which has the blue frame. The mouse has to
  be over the module. The other takes stay in their slots, sounds that you saved stay where
  they are, and **Bring back previous takes** in the right-click menu undoes the last removal.
  When the selected pad is empty and no takes are chosen, Delete removes the module, as
  everywhere in Rack.
- All the takes are played and saved, whatever LAYERS says by then.

## Saving

**SAVE** turns the sound's name into small letters, with underscores for spaces, and
adds a number where one is needed, so there is no need to type one. Saving never
replaces or removes anything. The tooltip shows what was saved.

### Folders for drums

Every sound is saved in the folder for its kind of drum. A code in the name says which:
`up-ss` goes into `ss`.

| Code and folder | Drum |
| --- | --- |
| `bd` | Kick drum |
| `sd` | Snare |
| `ss` | Side stick or rimshot |
| `cp` | Clap |
| `lt`, `mt`, `ht` | Low, mid and high tom |
| `ch`, `oh` | Closed and open hat |
| `cy` | Cymbal |
| `pc` | Percussion |
| `misc` | A name without any of these codes |

The code has to be a part of its own, between dashes, underscores or spaces. If there
are several, the last one counts.

### A single take

One take is saved as a file, such as `ss/up-ss.wav`. When that name is taken, the next is
`ss/up-ss-2.wav`, then `ss/up-ss-3.wav` and so on.

### Several takes

Several takes get a new folder of their own in the drum's folder, with the sound's name
and the next free number. How they were recorded shows in the names too:

| Variation mode | Folder | Files |
| --- | --- | --- |
| **DRIFT** | `sd/alia-sd-1` | `alia-sd-1-1.wav`, `alia-sd-1-2.wav` and so on |
| **VELOCITY** | `sd/alia-sd-v-1` | `alia-sd-1-v-1.wav` (the softest hit), `alia-sd-1-v-2.wav` and so on |

The number starts at 1. After that it is one more than the last set with this name,
counted separately for the two kinds. A number that a single take or anything else
already has is left out: with `sd/alia-sd-2.wav` there, `sd/alia-sd-1` is followed by
`sd/alia-sd-3`.

### Saving again, dragging, and the folder

Pressing **SAVE** again doesn't make a copy, as long as the takes, the name and the
folder to save in are the same and what was saved is still there.

Dragging takes out saves them in the same way first, unless they are saved already.
The other program can then use the files where they are. A sound without a name is
saved as `untitled`.

The files are 24-bit, at Rack's sample rate, and each is raised or lowered to a peak
of -1 dB. All of these folders are in `Music/Magpie/one-shots` in your home folder, or
another that you choose in the menu.

The patch keeps the takes too, saved or not, and so does Rack's autosave. It doesn't
keep the previous ones.
