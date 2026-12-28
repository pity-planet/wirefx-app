# Modulation blocks: how they are built, how to add one

Everything lives in `Source/dsp/effects/modulation/`, in the order of
`research/specs/modulation.json`. Blocks 1 to 18 come first here, 19 to 36 and
37 to 53 have sections of their own below. Read
`EFFECT_GUIDE.md` first; this page only covers what is particular to the family.

## Parts

| File | What it gives |
|---|---|
| `Modulation.h` | `ModEffect` and `MonoPedal` (frame of a block), `Phase` and the oscillator waves, `Lag`, `Ramp`, `Blend`, `rail`, `soft`, `Curve`, `traceStage`, `Photocell`, `AllPass`, `LowCut`, `LevelFollower`, `StereoOversampler`, parameter helpers |
| `Net.h` | Linear network from a netlist, with one optional pair of diodes. Fixed arrays, so a voice can be copied as a whole |
| `Networks.h` | One function per network of the circuits. Tests build the same networks from here |
| `Bucket.h` | Bucket-brigade line sampled by its own clock, compander halves |
| `Stages.h` | FET stage, transconductance stage, vibe stage, lamp |
| `PhaserVoices.h` | Complete audio paths of the circuit phasers with the sweep handed in |
| `Valve.h`, `Neon.h` | Triode curve and the double triode of the bias tremolo; lamp waveform of the neon tremolo |

## A mono pedal in five steps

1. **Networks.** Cut the schematic at every op-amp output and buffer. Write one
   function per piece in the block's `.cpp`, declare it in `Networks.h`. Node `"0"`
   is the bias voltage; supplies are left out. At most 12 capacitors per piece.
   `prepare (rate, hz)` makes the frequency axis exact at `hz`: use the corner of a
   steep filter, nothing for emphasis stages and mixers.
2. **Voice.** A plain struct with `prepare (rate, side)`, `reset()` and
   `run (volts, control)`. Members are values, never pointers to its own members and
   never containers: the frame copies the left voice to the right one on the audio
   thread. Clip op-amp outputs with `rail`.
3. **Effect.** Derive from `MonoPedal<Voice, Control>` and write
   - `dials()`: read `value (index)` (glided) or `picked (index)` (choices), set
     oscillator speed, `Net::set`, and gains through `to (ramp, gain)`;
   - `sweep()`: once per host sample, move the oscillator, work out the clock or the
     resistance per side;
   - `control (side)`: what `run()` gets;
   - `mayLink()`: false while the sides have to differ (Spread, stereo outputs);
   - `clear()`: reset the oscillator and `snap` every `Lag` to its first value.
   A block in which left and right meet derives from `ModEffect` and uses
   `StereoOversampler` (`PairedChorus.cpp`, `TwoTowerPhaser.cpp`).
4. **Register.** `void add<Name> (Registry&)` fills `EffectInfo`; add the call to
   `register.cpp` at the block's place in the specification.
5. **Tests.** Type the netlist again, from the specification, as text for `Nodal` in
   `Tests/ModulationTestTools.h` and compare. Add a line to the table in
   `ModulationTestContract.cpp`; it checks dials, tempo, reset, linking and extremes.

`CompactChorus.cpp` is the shortest complete example.

## Rules that are easy to miss

- **Speed knobs have no unit**, so the host cannot sync them. Every block has a last
  choice `note()`; `sweepHz (notes, knobHz, 0.05, 20.0)` uses it, `followSong()` in
  `beforeBlock()` lines the sweep up with the bar. `tempoSync` stays set on the knob.
- **Oscillators are not sines.** Integrator and comparator: `triangle` with
  `integratorHz`; capacitor and comparator: `relaxation` with `relaxationHz`. A pot
  ahead of the integrator: `potShare`. Reverse-audio series pot: `speedPot`.
- **Smoothing on the control voltage is part of the sound.** Several circuits have
  corners of 0.7 to 10 Hz there, which make fast sweeps smaller. Look for them.
- **Delay time** is `stages / 2 / clock`. Feedback: `read()`, run the loop, `write()`.
- **Loops without delay** (phaser feedback) are solved, not delayed by a sample:
  `AllPass::slope` and `offset` turn a chain into a straight line, `Net::held` and
  `direct` do the same for a network.
- **Transistor stages** without capacitors: describe them for `circuit::Circuit`,
  replace each capacitor by a battery at the voltage it settles to, and let
  `traceStage` make a `Curve`.
- **Pots with a knob for a mixer**: scale the source, or split the resistor between
  source and ground (`mixWet` in `MatrixFlangers.cpp`). Opening the resistor changes
  the load and with it the tone of the other path.
- **Switching circuits** (voice, routing): fade out for 4 ms, switch, fade in.
- Curves that take long to work out belong in `build()`. `dials()` runs on the audio
  thread, every 8 samples while something moves.

## Where blocks 1 to 18 differ from the specification

The schematics named as sources were read again while building. Where the drawing
says something else than the specification, the drawing was followed:

| Block | Specification | Built |
|---|---|---|
| `long-range-flanger` | limiter is a diode bridge with a hold capacitor inside | the four diodes are two strings of two, one each way, in series with 2.2 uF: a plain limiter at two diode drops |
| `pitch-vibrato` | emphasis with one 15k resistor, 197 pF read as 150 pF | R15 and R16 are both 15k and in parallel, C13 and C15 as well. The tests check both versions |
| `pitch-vibrato` | nothing on smoothing | 470k and 47 nF behind the transconductor: 7.2 Hz |
| `slate-flanger` | 10 uF smoothing without a value for the corner | 0.22 s with the 22k beside it, so the sweep shrinks above 1 Hz |
| `current-phaser` | Color feeds back through 270k | the switch shorts the 270k and grounds it when off, which also changes the input level |
| `paired-chorus` | crossed paths carry the wet signal of the other side | they connect the two output stages, direct sound included |
| `two-tower-phaser` | lamp | the driver lights an LED; generator 1 is a triangle like generator 2 |
| `tone-chorus` | treble end of the pot unknown | clockwise is treble |

Defaults that had to move, to stay within 3 dB of bypass or apart from another
block: `battery-flanger` Level 8 instead of 9 dB, `lamplight-vibe` Trim 2 instead of
6 dB, `amber-twin-phaser` Script Off instead of On (with On it is the amber phaser).
Two blocks order the added dials differently: `ensemble-chorus` and `two-tower-phaser`
have Note ahead of Headroom and Level.

Choices, not data: every range that a block's note calls "our choice"; the full
Regen, Enhance, Color and Feedback positions, whose trimmers are set for a loop gain
of 0.93 to 0.95; the FET (6 mA, -2.2 V); lamp and photocell laws; the noise of the
paired chorus. Trimmed to published figures: the chorus oscillator of the ensemble
chorus runs at 0.9 of its calculated speed.

## Tests

| Program | Covers |
|---|---|
| `ModulationTestNetworks` | every network against the nodal solver and the specification |
| `ModulationTestLine` | delay line, compander, diode solver, relaxation wave, sample rates |
| `ModulationTestChorus`, `ModulationTestFlanger` | whole blocks: speeds, delays, responses, limiters, gate |
| `ModulationTestPhaser` | voices at rest against complete netlists, then the blocks |
| `ModulationTestTremolo` | valve voltages, lamp, depth, pulse shape |
| `ModulationTestContract` | the same checks for every block |

The figures of the specification often leave coupling capacitors out. The tests then
correct for them by calculation and say so.

## Blocks 19 to 36

Written against the same frame, `ModEffect`. Their shared parts live in the namespace
`mr::modulation::parts`, because `Movement.h` has other parts with the same names; begin a
new `.cpp` with `using namespace parts;`.

| File | What it gives |
|---|---|
| `Voices.h` | `Edge` (pulse without corners), `Waver` (triangle or sine, changed without a jump), `Wander`, `EvenBlend`, `Changeover` (fade out, switch, fade in), `WetBand`, `TrebleShelf`, `BandSplit` (fourth order, flat sum), `Damping` (solvable inside a loop), `Sway` (delay and sweep of a chorus voice) |
| `Rotor.h` | `Rotor` (inertia, slipping belt), `Radiator` (outlet on a circle, two microphones, mirror images for the walls), `Crossover`, `HornAndDrum`, `Tacho` for the readouts |
| `RotaryAmp.h` | Both valve amplifiers: driver curves solved from a netlist, grid current with blocking, feedback solved per sample |

- **A dial moves a delay only through a lag** (`Sway`, `Lag`), never straight from
  `dials()`: steps of 8 samples are heard as a buzz. `ModulationTestHandling` throws every
  dial and switch and listens above 5 kHz.
- **Whatever goes into an emptied line after a switch is faded in as well**, or its front
  clicks one delay later (`StudioFlanger.cpp`).
- The rotary blocks have no Note: their rates are in hertz, which the host can set, and a
  rotor with inertia has no phase to keep. They report their speed as a readout.
- `Bench` presses only on/off switches while it plays. Ramp, Rise and Fall of the cabinets
  need the Slow/Fast choice to move, so it calls them inaudible; `ModulationTestRotary`
  measures them.

Where they differ from the specification or needed a decision:

| Block | Specification | Built |
|---|---|---|
| `still-water-chorus` | sweep 2.0, 2.5, 1.5 ms | the published table has a plus-minus sign: that much to either side. `paired-chorus` takes 2.5 ms as the whole width |
| `still-water-chorus` | crossed share, no values | 0.35 of the other side above 600 Hz, inverted; rack level into the compander 12 dB lower than the jack |
| `step-tremolo` | step list of the original includes random | not there; every count from 1 to 16 is |
| `rotary-tall`, `rotary-short` | horn 1 to 3 s, drum 5 to 9 s | horn 1.2 s up and 1.9 s down, drum 6.5 and 5.3 s |
| `rotary-tall` | amplifier values | supply (300 V), valve curves of the 6550 (3/2 law, cut off 15 V below the bias) and plate limit are estimates |
| `rotary-short` | topology only | 12 dB of feedback, 1k and 15k under the pair: estimates |
| choruses | sweep in ms is a choice | 7 ms at most, divided by 1 + rate / 1.2 Hz |
| `studio-vibrato` | deviation in cents | the pitch follows the wave; the delay is worked out from its speed, so slow and deep settings delay the sound |

| Program | Covers |
|---|---|
| `ModulationTestPulses` | trem-pan, crossover and step tremolo, sample by sample |
| `ModulationTestRotor` | rotor, moving outlet against geometry, crossover, both amplifiers |
| `ModulationTestRotary` | the five rotary blocks: speeds, ramps, directions, what stands still |
| `ModulationTestVoices` | digital choruses and studio vibrato |
| `ModulationTestDelayLines` | still-water, mirror and three-line chorus |
| `ModulationTestLoops` | studio flanger and studio phaser against formulas |
| `ModulationTestHandling` | clicks from dials and switches |
| `ModulationTestStudioContract` | the common contract for these blocks |

## Blocks 37 to 53

Studio tremolo to still detune, registered in `registerMovement.cpp`. Same frame, shared
parts in `mr::modulation::movement`.

| File | What it gives |
|---|---|
| `Movement.h` | dials in real units, `Place` (constant power), `FadeIn` (90 % after the rise time), `Steepener` (triangle to square with 3 ms edges), `softSquare` (no folded partials), `SlowNoise`, `Wheel`, `Jump` (delay that does not bend the pitch), `Tuned` (section solvable inside a loop), `Quadrature` (two copies 90 degrees apart) |
| `NoteFinder.h` | names the note of one string from 30 Hz to 1.2 kHz, two periods after the pick |
| `PartialTurner.h` | detunes chords by a few cents: 171 ms frames, the last 32 ms played |

- **Put every dial into a `Ramp` or a `Lag`**, filter corners, Q and loop gains included.
  A new corner every 8 samples buzzes at 6 kHz. Switches that move a delay, a sweep or a
  polarity fade through `parts::Changeover`. `ModulationTestMovementHandling` found 19 of
  26 cases clicking before that was done.
- **Random blocks step with `Phase`**: a new value only when the phase wraps forwards.
  While it is pulled into line with the song it can slip back over the edge and come again
  (`TumbleFilter`, `ChewedTape`).
- **Switches that are pressed while playing are `Unit::onOff`** (Trigger, Hold,
  Intelligent), although the specification lists them as a choice of Off and On. Only then
  does `Bench` press them, and an interface can offer them to a footswitch.
- Tape colour, frequency shift, ramp ring, loose double and still detune have no Note:
  nothing in them runs at a rate.
- `PartialTurner` trades lateness for steadiness: a window that falls quickly lets partials
  less than 40 Hz apart leak into each other. Measured at 8 cents, rms movement of the level of
  a guitar triad and of a bass fifth with octave: 1.7 and 3.6 dB with 21 ms, 0.8 and 2.5 dB
  with 32 ms, 0.3 and 1.9 dB with 43 ms. A splicing shifter with 26 ms of room was tried
  first. It is steadier for single notes, but a splice cannot fit every string of a close
  chord, and the bass chord was more than 3 dB off for 12 to 40 % of the time.
- `Bench` calls the Rate of the touch flanger inaudible. It only counts with Control on
  Oscillator, as on the unit, and none of the bench's fixed random settings has that
  together with depth and mix. `ModulationTestTouch` measures it.

Where they differ from the specification or needed a decision:

| Block | Specification | Built |
|---|---|---|
| `pattern-slicer` | Rate without a meaning for the steps | beats per second, four steps each; Attack 50 is flat |
| `follow-panner` | tempo sync | Note sets the speed; the sweep keeps to the bar only at sensitivity 0 |
| `dynamic-flanger` | reversal for the detector | acts in all three modes: the manual names it for the manual one too. Manual is the place the playing pushes the delay away from |
| `endless-phaser` | notch bands | the wet sound is twice the notches less the input, so that Mix 50 is deepest, as in a phaser |
| `warble-filter` | ripple limits at Depth 10 and 100 | met for five tones from 350 to 1400 Hz; how much of the all-pass is added grows with Depth |
| `tracking-ring` | ratios unknown | 1/4 to 8, 1.41 in the middle; fixed carrier 50 Hz to 5 kHz |
| `ramp-ring` | time to 90 % | S-shaped; Fall is the time until the input passes untouched |
| `tape-colour` | head bump, an octave per speed | 30, 60 and 120 Hz. Hysteresis is left out |
| `chewed-tape` | 1x | the curve runs at 2x, as the guide asks |
| `take-doubler` | copies panned apart | a single one stays in the middle |
| `still-detune` | short delay, reported | the direct sound is not delayed, so `latencySamples()` is 0; a readout shows how far the voices are behind |

| Program | Covers |
|---|---|
| `ModulationTestPanning` | studio tremolo, touch panner, slicer, gain sample by sample |
| `ModulationTestSweeps` | warp vibe, endless phaser (30 s, every notch followed), warble, twin sweep, tumble filter |
| `ModulationTestTouch` | touch flanger: limits, detectors, times, comb with loop |
| `ModulationTestRings` | the three rings, note finder, frequency shift |
| `ModulationTestTape` | tape colour and chewed tape |
| `ModulationTestTakes` | loose double, still detune with chords |
| `ModulationTestMovementHandling` | clicks from dials and switches |
| `ModulationTestMovementContract` | every dial against the specification, tempo, reset, extremes, tails |

## Pedals asked for by name

`registerIcons.cpp` holds twenty well-known pedals that were missing from the list. They follow the
same rules; two headers came with them:

| File | What it gives |
|---|---|
| `SweptPedal.h` | `MonoPedal` with one sweep, and behind the pedal's own dials always the same four of ours: Mix, Level, Spread, Note. A block writes `panel()`, `start()` and `move()` |
| `MoreStages.h` | `BentStage` (square law, nothing done against it), `HalfDrainStage` (half of the signal on the gate), `LitCell` (a photocell that darkens the more slowly the darker it is) |

- **Speeds, delays and notches in the tests come from the parts**, worked out by hand, not from
  the code: `ModulationTestIcons facts`.
- **A pedal with two jacks starts at Mono.** Several of them send dry plus wet to one jack and
  dry minus wet to the other. Summed again that is only the dry sound.
- **A block whose circuit clips early sets `inputDb`** (`CornflowerChorus.cpp`,
  `MustardFlanger.cpp`): the diodes in front of a 5 V delay line take the wet signal from a loud
  guitar, as they do in the pedal.
- The Phase 45 stands on the same drawing as the `45` position of `amber-twin-phaser`. The flanger
  M-117 of 1976 has the values of `slate-flanger`, so it is only a search name there.
