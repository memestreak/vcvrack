# Magpie Utilities for VCV Rack

A VCV Rack 2 plugin with four modules:

- **Pad Strip**, below: one strip at the start of a drum's row.
- **[CV 8](docs/cv-8.md)**: eight channels of CV each way through any
  channels of an audio device.
- **[Drum CV](docs/drum-cv.md)**: a trigger and ten named CVs for a hardware
  drum, with velocity, drift and presets.
- **[Capture](docs/capture.md)**: records a drum's hits, trims them and saves
  them as one-shots for a sampler.

## Pad Strip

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

`src/PadCore.hpp` and `src/PadModule.*` hold everything the module does. A strip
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
