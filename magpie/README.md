# Magpie Utilities for VCV Rack

Tools for making multi-layer samples from hardware synthesizers, in VCV Rack 2.

They play one sound on the hardware several times, softer and harder or with small
random differences, record every hit, and save the trimmed takes as numbered
WAV files, ready to load as the layers of one pad in a sampler. They are made for drum and
percussion modules with trigger and CV inputs, and work with other synthesizers that
take those and make sounds that die away.

| Module | What it does for a multi-layer sample |
| --- | --- |
| [Drum CV](#drum-cv) | Shapes the sound, and changes it from hit to hit |
| [CV 8](#cv-8) | Carries the trigger and CVs to the hardware |
| [Capture](#capture) | Plays the hits, then records, trims and saves them |
| [Pad Strip](#pad-strip) | Starts a sound's row in a patch with many sounds |

Each module also works without the others.

## How they work together

    Capture -- trigger, velocity --> Drum CV -- trigger, CVs --> CV 8 --> hardware
       ^                                                                     |
       +------------------------------- audio -------------------------------+

1. Patch Capture's **TRIG** and **VEL** to the trigger input and **VELOCITY** on Drum CV.
2. Patch Drum CV's outputs to **TO DEVICE** on CV 8, and the audio device's outputs to the
   synthesizer. The device must be DC-coupled. One CV 8 has eight channels, so choose the CVs
   that matter most for the sound, or use a second one on other channels.
3. Bring the synthesizer's sound back into Rack, through **FROM DEVICE** on CV 8 or VCV's
   own Audio modules, and patch it to Capture's **AUDIO IN**.
4. Set the sound with Drum CV's knobs, and the rings for how much the hits differ.
5. Set both modules to **VELOCITY** for layers from soft to hard, or both to **DRIFT** for
   variations of the same hit.
6. In Capture, choose one to eight **LAYERS**, press **CAPTURE**, and then **SAVE**.

## Drum CV

<img src="docs/drum-cv-velocity.png" width="675" alt="Drum CV in VELOCITY mode, with a snare for the SSF Entity Ultra-Perc">

Sends a trigger and up to ten named CVs to one drum. Each knob is a voltage, and the ring
around it is how much that voltage changes with velocity or drifts at random, so the layers
differ in tone and not only in level. It has presets for several hardware drum modules, and
you can add your own.

[Guide to Drum CV](docs/drum-cv.md)

## CV 8

<img src="docs/cv-8.png" width="270" alt="CV 8 with channels 13 to 20 of an audio device">

Connects Rack to the hardware: eight channels of CV each way, through any channels of an
audio device. Each channel can be calibrated, so the hardware gets the voltages that Drum CV
shows. It isn't tied to sampling, and carries any CV or audio.

[Guide to CV 8](docs/cv-8.md)

## Capture

<img src="docs/capture-velocity.png" width="360" alt="Capture with eight takes, from soft to hard">

Plays the sound one to eight times, records each hit until it is silent, and trims it. Several
takes are saved together in a folder of their own as 24-bit WAV files, numbered from the
softest hit to the hardest in **VELOCITY**. Each is brought to the same peak level, so the
sampler sets how loud the layers are.

[Guide to Capture](docs/capture.md)

## Pad Strip

<img src="docs/pad-strip.png" width="180" alt="Pad Strip for a kick drum">

One strip for the start of each sound's row, in a patch with many of them. It names the sound,
keeps notes on its settings, and passes on its trigger, velocity and audio. It
doesn't record or make layers itself.

- **Name and notes:** two plain text fields, saved with the patch. A double-click selects all the text.
- **Trigger:** the input goes unchanged to four outputs. The button adds a 10 V
  pulse, even while the input is held high.
- **Audio in:** L and R is stereo, L alone is mono, R alone stays on the right.
- **Audio out:** L and R is stereo. L alone is everything in mono.
- **Velocity:** OUT holds the velocity of this pad's last hit, so one cable from
  the keyboard can feed IN on every strip. With nothing in, every hit is full.
- **Startup:** silent until the drum settles, because some drums play a hit by
  themselves every time a patch opens.

## Build

    make art     # redraws the SVGs in res from src/*Layout.hpp
    make test    # tests the logic, the module and the drawing without Rack
    make dist    # makes dist/Magpie and a .vcvplugin package

These need the Rack SDK, 2.6 or later, from <https://vcvrack.com/downloads>. They
look for it in `~/rack_sdk`. If yours is elsewhere, say so:

    make dist RACK_DIR=/path/to/Rack-SDK

`make test` also draws the panels, with Rack's own drawing code and example settings, and
saves the pictures in `build`. The ones in this readme and the guides are copies of those.

`src/PadCore.hpp` and `src/PadModule.*` hold everything Pad Strip does. A strip
of another width needs only a layout like `src/Layout.hpp` and a widget like
`src/PadStrip.cpp`.

CV 8 is split the same way: `src/Cv8Core.hpp` has the voltage, calibration
and channel maths without Rack, `src/Cv8Port.*` the audio device,
`src/Cv8Module.*` the engine side and `src/Cv8.cpp` the panel.

So is Drum CV: `src/DrumCvCore.hpp` has the voltages and trigger timing without
Rack, `src/DrumCvPresets.*` the preset files, `src/DrumCvModule.*` the engine
side, `src/DrumCvScreen.*` the drawing and `src/DrumCv.cpp` the panel. Its
factory presets are in `res/drum-cv`.

And Capture: `src/CaptureCore.hpp` has the recording, trimming and playing without
Rack, `src/CaptureFiles.*` the WAV files, `src/CaptureModule.*` the engine side,
`src/CaptureScreen.*` the drawing and `src/Capture.cpp` the panel. `src/DragOut*`
drags files to other programs, so far only on macOS.

The package is called Magpie Utilities, but its slug is just `Magpie`. Never
change the slugs `Magpie`, `PadStrip`, `CV8`, `DrumCV` and `Capture`: saved
patches find the modules by them.

## License

Copyright (c) 2026 Jeremy Ellington

MIT, in `LICENSE`: use it for anything, and keep the copyright notice with it.

The Magpie name and logo are not covered by the MIT license, and all rights in
them are reserved. If you share a changed version, use your own name and logo.

The fonts have their own license, the SIL Open Font License: Manrope's is in
`res/fonts/OFL.txt`, Space Grotesk's, used for the title, is in
`res/fonts/OFL-SpaceGrotesk.txt`, and Space Mono's, used for Drum CV's
names and notes and Capture's names, is in `res/fonts/OFL-SpaceMono.txt`.
