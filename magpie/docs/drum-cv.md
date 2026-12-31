# Drum CV

Plays one drum with a trigger and up to ten CVs, to find its sounds before
sampling it. It is meant for hardware: patch its outputs to
[CV 8](cv-8.md), or any other way out of Rack.

![Hits that drift](drum-cv-variation.png)

- **MODULE** names the drum. It sets the labels, the voltage ranges and which CVs
  are used. The others are faint and send 0 V.
- **SOUND** is a starting point for that drum: all the knobs and rings, and the note.
  Choosing a module loads its first sound. The factory's are estimates, to be tuned
  by ear.
- The **notes**, below the two names, say how the drum's own knobs and switches should
  be set by hand. Click the box to type, or double-click it to select all the text, as
  in any of the modules' text fields. The note belongs to the chosen sound, see
  [below](#notes).
- Each **knob** is a voltage. Drag it, or right-click it to type one. You hear it
  at once.
- The **number** above each knob is the CV OUT that it sends.
- Click a knob's **name**, below it, to rename it, up to 8 characters. The name belongs to the
  chosen module, see [below](#names-of-the-knobs). Right-click it for the voltage
  range.
- The jack below each name adds a voltage from another module to that knob, see
  [below](#cv-inputs).
- The round **TRIG** button plays a hit. So does **Space**, with the mouse anywhere
  over the module, unless you are typing in a label or the note.

## Basimilus Iteritas sounds

The Alter and the Alia have eight sounds each:

- The Alter's **Kick** was set by ear on the hardware.
- The Alia's **Kick**, and **Simple Snare, Clap** and **Closed Hat** start from the drawings in
  Noise Engineering's [patchbook for the Alter][patchbook] (a PDF).
- **Tom** is the patchbook's kick at a higher pitch, a tip from the same patchbook.
- **Open Hat** and **Cymbal** are our own variations on its hat, and **Snare** is
  our own too.

The knob positions were read off the drawings, and the velocity amounts are ours.
A CV whose knob is at the end of its range has no room for harder hits there.

On the Alter, turn all of the module's own knobs fully down and set its
switches to Skin and Bass. The **MODE** and **RANGE** CVs choose the settings from
there, so patch those two as well. Without them, set the switches by hand:

| Sound | Mode | Range |
| --- | --- | --- |
| Snare, Simple Snare | Skin | Alto |
| Kick | Metal | Bass |
| Tom | Liquid | Bass |
| Clap | Metal | Alto |
| Closed Hat, Open Hat, Cymbal | Metal | Treble |

The Alter's other pitches are worked out from one measured kick and the patchbook, and the
Alia's sounds have not been tried on the hardware, so tune by ear.

[patchbook]: https://cdn.shopify.com/s/files/1/0552/0923/0485/files/BIA_patchbook_1c7dc766-c0a7-4fad-b9f8-41990cbf7cd3.pdf

## Incus Iteritas Alia sounds

- **Kick, Snare, Clink** and **Whoosh** were set by ear on the hardware.
- **Wobble Kick, FM Pluck** and **Supersaw Stab** are starting patches in Noise
  Engineering's [manual][incus]. The knob positions were read off its drawings, which
  give no pitch. These three have not been tried on the hardware.

The velocity amounts are ours. Tune Pitch by ear.

Turn the module's own knobs fully down, except Pitch, and set its switches to Grind and
Bass. The **G/I/H** and **B/A/T** CVs choose the settings from there, as we take it from
the Basimilus Iteritas Alter, because the Incus manual doesn't say. If you don't patch those two,
set the switches by hand:

| Sound | Mode | Range |
| --- | --- | --- |
| Kick, Wobble Kick, Supersaw Stab | Grind | Bass |
| Snare | Grind | Alto |
| Clink | Impact | Treble |
| Whoosh, FM Pluck | Heavy | Alto |

[incus]: https://noiseengineering.us/manuals/incus-iteritas-alia/

## Shakmat Archer's Rig sounds

**Closed Hat, Open Hat, Cymbal, Shaker** and **Cowbell** are our own estimates from the
[manual][archer]. None has been tried on the hardware, so tune by ear.

Patch the trigger to **OH TRIG** for all of them, the closed hat too: the manual describes
the decay CV only for the open hat. Hold **CLOSED** and turn Decay fully down once,
so that the closed hat's decay, which is also the open hat's shortest, is out of the way.
Then set the module's four knobs to noon, and in its menu:

| Sound | SRC | FX | FILT | RNG |
| --- | --- | --- | --- | --- |
| Closed Hat, Open Hat | 808 | any | HiPass | Medium |
| Cymbal | Metal | Ring Modulation | HiPass | Low |
| Shaker | Grains | any | Band-pass | Medium |
| Cowbell | Bell | any | Band-pass | Full |

Set GAIN to 6, and VLCT to 0 for the widest range from soft to hard. Where FX is
"any", **EFFECT** at -5 V should bypass it, as the knob does when fully down. That the CVs
add to the knobs is our assumption, because the manual doesn't say.

In DRIFT, **VELOCITY** stays at its knob, 2.5 V. Turn it up to 5 V for full level.

**PRESET** chooses one of the module's own 16 presets in the current bank. A preset
brings its own menu settings and knob positions, so leave that jack unpatched to use the
settings above. The manual doesn't say which voltage gives which preset.

[archer]: https://shakmat.com/doc/ar/AR-User_Manual.pdf

## What makes hits differ

The ring around each knob shows and edits one of two amounts. Drag it,
double-click it to reset it, or right-click it to type. The voltage of a knob or a ring
shows in its tooltip while the mouse is on it.

**Cmd-click** a knob or its ring (Ctrl-click on Windows and Linux) to set the
amount that shows, drift or velocity, to 0. The knob stays where it is. Cmd-drag is still Rack's fine adjustment.

- **DRIFT**, the default. Every hit is off by a random part of this amount, up
  or down. The velocity amounts wait unused.
- **VELOCITY**. The knob is the softest hit, and the dot on the ring is where the
  hardest one lands. Strengths in between are in proportion. The same strength always gives the same voltages. To add the
  random drift here as well, right-click the switch or the panel and turn on
  **Add drift in velocity mode**.

![Hits that change by velocity](drum-cv-velocity.png)

In DRIFT, a click anywhere on the touch strip plays a hit, as **TRIG** does.

In VELOCITY, click the touch strip to play a hit, softer toward the left and harder
toward the right. Hold the button and drag to change the strength without playing. The
strip's tooltip shows the strength under the mouse, and the one that the trigger button
and **Space** play: the last one you clicked or dragged to. That is the hardest until
you use the strip, and again when you open the patch.

The trigger input, below **TRIG**, plays the hardest hit. With a cable at the **VELOCITY** jack,
that sets the strength for the trigger input, the trigger button and **Space**, from 10 V for the
hardest to 0 V for the softest. The strip still plays its own.

The trigger rises with the strength too, from 4 V to 8 V, because some drums play
harder for a higher trigger, such as SSF's Metalloid. The others need no more than
that it is high enough. In DRIFT the trigger is always 5 V.

To set many amounts to zero in one undo step, **Cmd-click** (Ctrl-click on Windows
and Linux):

- **DRIFT** or its icon, for all the drift.
- **VELOCITY** or its icon, for all the velocity amounts.
- The switch or **VARIATION MODE** below it, for both.

The knobs, the mode and the amounts of the CV inputs stay. The right-click menus of
the switch and the panel can reset all the drift or all the velocity too.

Nothing ever leaves the CV's range. Switching between the two loses nothing.

## CV inputs

Each knob has a CV input, the jack that a line joins it to. A cable there turns the
knob's ring blue. The ring is then the
input's amount, from -100% to +100%, with zero at the top. It starts at zero, so
turn it to hear the CV.

![CV inputs in use](drum-cv-inputs.png)

- Drag the ring up for more of the CV, or down to turn the CV upside down.
  **Cmd-click** the ring or its knob to go back to zero.
- The knob sends its own voltage plus the input times the amount. At +100%, a
  knob at 1 V with 2 V coming in sends 3 V. At -50% it sends 0 V.
- That knob's velocity and drift are paused, and come back when you pull the
  cable out.
- The amounts are saved with the patch. Choosing another sound doesn't change
  them.

## Timing

A hit sets the voltages first, waits 5 ms so that the drum has them, and then
sends a 10 ms trigger. The right-click menu can make the wait 20 or 50 ms. The
voltages are steady until the trigger ends.

At any other time a knob you turn, or a CV input, changes its voltage at once, without waiting for a
hit, so you hear it while a sound still rings. What the last hit added for velocity
or drift stays added. Rings count from the next hit.

- A hit during the trigger ends it and starts over.
- A hit during the wait replaces the one that was waiting, and the wait starts
  over. If only its random part or its CV inputs would differ, it counts as the same hit.
- A CV input may come up to 1 ms after the trigger. That doesn't make the wait
  longer.
- Velocity may come up to 1 ms after the trigger. The wait then starts at the
  velocity.

## Names of the knobs

A label you rename belongs to the chosen module, a built-in one too. It is saved
when you leave the label, and shows for all of the module's sounds, in every patch
and in the other Drum CVs that have the module. Undo and redo save it too.

**Restore built-in names** in the MODULE menu brings back the names that a built-in
module came with, in one undo step. It is gray when there is nothing to restore.

- Without a module, or with one that isn't on this computer, a name stays in the
  patch.
- Before version 2.5.1 names were only in the patch. A patch in which you had
  renamed a label keeps its names, until you choose the module again. Rename a
  label there, and all the names you see become the module's.
- If the names can't be saved, the MODULE menu says so. They stay in the patch, and
  the next rename tries again.

## Notes

A note you edit is saved with the chosen sound when you leave the note, for a
built-in sound too, and shows whenever you choose that sound. Undo and redo save it
too. Only the note is saved: knobs and rings you turned are not.

**Restore the built-in note** in the SOUND menu brings back the note that a built-in
sound came with, in one undo step. It is there only if you changed that note.

- Without a sound, or with one that isn't on this computer, a note stays in the
  patch.
- A patch with another note than the sound's keeps it, until you edit it or choose
  the sound again.
- If the note can't be saved, the SOUND menu says so. It stays in the patch, and
  the next edit tries again.

## Your own presets

In the MODULE menu:

- **Add a module…** asks for a name, and makes a module of your own with ten CVs
  from 0 to 5 V and no sounds yet. Rename its knobs by clicking the labels.
- **Save a copy of this module…** saves the labels, ranges and used CVs you see
  under another name. The sounds aren't copied. For a module of your own, the same
  name saves new ranges and used CVs, and keeps its sounds.
- **Delete…** is there for a module of your own, and takes its sounds along. Its
  file goes to the folder `deleted`, beside the others. To get the module back, move
  the file out of there.

In the SOUND menu:

- **Add a sound…** saves the knobs, rings and note as a new sound of the chosen
  module, which can be a built-in one.
- **Update** saves them over the chosen sound, if it is your own.
- **Delete…** is there for a sound of your own. It can't be brought back.

Deleting takes a second click, and so does replacing one of yours by typing its
name. The knobs, labels and note in the patch stay. Built-in modules and sounds can't
be replaced or deleted.

Your presets are in Rack's user folder, in `Magpie/drum-cv`, one file for each
module, and the MODULE menu opens that folder. A file that can't be used is listed
in the menu, with the reason, and left alone.

`src/DrumCvPresets.hpp` describes the files.
