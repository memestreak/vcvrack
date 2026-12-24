# CV 8

Eight channels of CV each way between VCV Rack and an audio device. Unlike VCV's
Audio 8, it can start at any channel, and separately for sending and receiving.
Each channel can be calibrated, for accurate V/Oct.

It works with any audio device Rack can open. To carry steady voltages, the
device must be DC-coupled.

![The panel](cv-8.png)

- **TO DEVICE** sends. Polyphonic cables are added up to mono.
- **FROM DEVICE** receives.
- The round lights are red for positive and blue for negative. The bar lights when a signal is more than the converter can take.
- Click the top three rows to pick the driver, device, sample rate and block
  size. Click **OUT** or **IN** to pick the first channel.
- The first channels start at 13, not 1, so that a new module doesn't send CV to
  the speakers. On a device with fewer channels, pick them yourself.
- 10 V in Rack is digital full scale before calibration. Nothing is filtered.
- Bypassed, or when Rack can't keep up, a channel sends 0 V. With nothing plugged
  in it sends digital silence, without the calibration's small correction.

The line under the channels says what needs attention: resampling, fewer than 8
channels, or another module that sends on the same channels, where only one of
the two would be heard. Set Rack's **Engine > Sample rate** to **Auto** and leave
this the master audio module to avoid resampling.

All modules on one device share its sample rate and block size.

## Example: an ES-10 on a Fireface

An Expert Sleepers ES-10 on the ADAT channels of an RME Fireface UCX II, which
are 13-20 there:

    module jacks <-> Core Audio <-> Fireface 13-20 <-> ADAT <-> ES-10

1. **ES-10 jumper.** Only needed to receive CV. The inputs ship AC-coupled,
   which is fine for audio but can't hold a steady voltage. To change that, move the jumper at the top of the board to DC coupling, as page 6 of
   its manual shows. Leave the inputs at modular level, not line level.
2. **Cables.** Fireface ADAT out to ES-10 in, and ES-10 out to Fireface ADAT in.
3. **Clock.** The ES-10 follows the Fireface, so set the Fireface's clock to
   Internal, at 48 kHz or 44.1 kHz. ADAT has only 4 channels at 88.2 or 96 kHz.
4. **TotalMix.** The voltage must arrive unchanged:
   - Send software playback ADAT 1-8 to hardware outputs ADAT 1-8, each to its
     own number, with every fader at 0.0 dB and pan centered on stereo pairs.
   - Take everything else out of those outputs' submixes.
   - Turn off EQ, dynamics, low cut, mute, phase and Loopback on the ADAT
     channels, inputs and outputs.
5. In the module, choose **Core Audio**, the Fireface, 48 kHz and a block size.
   OUT and IN start at 13-20.

## Calibration

Every device has its own full scale. The ES-10 gives up to 11 V and takes up to 12 V, so before calibration 5 V comes
out near 5.5 V and 5 V in reads near 4.2 V. Let it warm up first. The result is
only as good as the meter: one rated at 0.5% may be 25 mV off at 5 V.

**Each output**, from the right-click menu:

1. **Calibrate TO DEVICE > TO n**, with the meter on the device's output jack n.
2. Click **Send raw 0 V** and type the reading.
3. Click **Send raw 5 V** and type the reading.
4. Click **Save calibration**. Closing the menu stops the test voltage.

**Each input**, after its output:

1. Patch the device's output n to its input n. Its inputs must be DC-coupled.
2. **Calibrate FROM DEVICE > FROM n**. It takes about two seconds.

Readings that can't be right are refused and change nothing. **Reset
calibration** clears one channel or all of them. Calibration is saved with the
patch, and Rack's Initialize keeps it. **Use this calibration for new modules**
saves it in Rack's user folder, in `Magpie/cv-8.json`.

## In a DAW

In the Rack Pro plugin, choose the **DAW** driver. It starts at channel 1,
because the DAW does the routing, and remembers its own first channels.
Give the track enough channels, send them to the device's outputs, and keep every
fader, pan and effect on the way neutral.

## Test plan

With the ES-10. Test 4 needs its inputs DC-coupled.

1. Patch a slow LFO to each TO jack in turn. The matching ES-10 jack lights, in
   order from 1 to 8.
2. After calibration, send a steady 5 V. The meter reads 5.00 V, within 5 mV.
3. Send V/Oct to a hardware oscillator. It tracks across 5 octaves.
4. Patch ES-10 output 1 to input 1 and a gate to TO 1. FROM 1 gives the same
   gate, with slight ringing at its edges from the converters. **Measure round
   trip > TO 1 to FROM 1** shows the latency.
5. Save the patch and open it again. The device, channels and calibration are
   all back.
