# The filter family

Specification: `research/specs/filter.json` (58 blocks). Sources:
`Source/dsp/effects/filter/`. Tests: `Tests/FilterTest*.cpp`. The rules of
`EFFECT_GUIDE.md` apply; this page only says how the family's own parts fit together.

## Parts

| File | What it gives |
|---|---|
| `FilterDsp.h` | parameter descriptions (`knob`, `percent`, `decibels`, `logDial`, `choice`, `toggle`), `addBlock<T>`, pot tracks, `limitedTravel` (Pedal Min and Max), `ringSeconds` and `bellSeconds` (how long a resonance rings), `Rail` (op-amp supply), `blendLog`, `threePointLog`, `Follower`, `StepClock`, `tanhSlope` |
| `FilterBlock.h` | the frame of every block: parameters with glides, a control tick every 16 samples, second channel only when needed, wet/dry blend with matching delay |
| `Swept.h` | `SweptFilter` (any second-order shape, moving), `wahShape`, `lowShelf`, `highShelf`, `RingingLowpass` (four poles, resonance without bass loss) |
| `Network.h/.cpp` | circuit solver: `Netlist` describes, `Network` computes; any number of resistors may move while it runs; transistors, diode pairs, transconductance amplifiers, op-amps with or without rails |
| `NetBlock.h` | a block that is one netlist per side, in volts, oversampled |
| `WahNet.h` | the two-transistor coil wah and the parts of eight pedals |
| `OptoCircuit.h` | input stage, rectifier and lamp driver, photocell, photocell state-variable filter with rails |
| `LadderCircuit.h` | transistor ladder, exponential current source, peak-hold follower |
| `DiceCircuit.h` | two-amplifier OTA filter as a netlist, its detector |
| `EqDsp.h` | for blocks 32 to 39: `bell`, `eqLowShelf`, `eqHighShelf`, `eqLowpass`, `eqHighpass` (sections that follow their analogue curves without oversampling), `EqSection` (asleep at 0 dB), `Cut` (Butterworth, first to fourth order), `Relay` (cross-fade between two copies of a filter) |
| `MotionDsp.h` | `PickDetector` (peaks between the samples), `PowerWindow` (root mean square), `OnsetDetector` (start of a note), `SingingFilter` (two poles up to self-oscillation), `Outputs` (LP, BP, HP crossing over), `Ease` |
| `LoomCircuit.h` | the eight resonators of `filter.resonator-bank` from their parts |
| `SliderCircuits.h` | `SliderStage`: one amplifier, any number of sliders, a series resonance on every wiper, solved exactly with rails |
| `Sections.h` | for blocks 40 to 58, in `mr::filter::voicing`: `bell`, `fitted` (a section that keeps its analogue curve up to 20 kHz), `Cuts` (low and high cut with an off position), `Switched` (cross-fade between two types), `Ramp`, `typicalGain` and `EvenLoudness` (make-up gains) |
| `Attack.h` | `AttackSense` (1 at the start of a note, at any level), `NoteWatch` (start and end of notes), `Exciter` (second harmonics that follow the level) |
| `Speech.h` | vowels, the mouth in parallel and in series, driver and tube of a talk box |
| `PickupModel.h` | loaded pickups and the section that turns one into another |
| `BodyModes.h` | body resonances from sizes, `ModeBank`, the dense field above 1.5 kHz |

## Adding a block

1. Read its entry in the specification. `implementation` names the method,
   `checks` the numbers it has to meet, `openPoints` what the note has to admit.
2. Write the class in a `.cpp` of its own or of its group, in an anonymous
   namespace inside `mr::filter`. The parameter enum has the order of the
   specification: the frame hands parameters over by index.
3. End the file with `void add<Name> (Registry&)`, which fills an `EffectInfo`
   and calls `addBlock<T> (r, info)`.
4. Add one declaration and one call to `register.cpp`, in the order of the
   specification. Nothing else has to be edited; CMake finds the files.
5. Add checks to a `Tests/FilterTest<Group>.cpp`. Each program has its own
   `main()` and stays under a minute. `contract (id)` covers what every block owes.
6. Make sure `Docs/catalog/filter.json` still says the truth about the block.

### A block without a circuit

```cpp
class Example : public FilterBlock
{
public:
    enum Param { freq, mix, level };
    explicit Example (const EffectInfo& i) : FilterBlock (i) {}      // (i, 2) when render() runs at twice the rate
    double tailSeconds() const noexcept override { return 0.1; }
protected:
    void start() override           { for (auto& f : side_) f.prepare (rate()); }   // the only place to allocate
    void clear() noexcept override  { for (auto& f : side_) f.reset(); }            // no memory of earlier sound
    void follow() noexcept override { side_[1] = side_[0]; }                        // right takes over from left
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override                                                // every 16 samples
    {
        for (auto& f : side_) f.aim ({ value (freq), 4.0, 0.0, 5.0, 0.0, 0.0 }, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override  // at most 16 samples of one side
    {
        for (int i = 0; i < n; ++i) out[i] = side_[(size_t) side].process (in[i]);
    }
private:
    std::array<SweptFilter, 2> side_;
};
```

- `value (i)` glides, `selected (i)` and `isOn (i)` are switches, `fresh()` is true
  in the first tick after `reset()`: jump to the target instead of gliding.
- `aim()` lengths count inner samples: `kTick * factor` when oversampled.
- `listen()` sees both inputs before `render()`: for one detector that moves both sides.
- A detector that moves a filter quickly belongs inside the oversampled loop: a rectifier
  folds harmonics as readily as a clipper (-50 instead of -94 dB in `filter.env-opto`).
- `paired()` returns false when left and right differ on purpose (see `MirrorWah.cpp`).
- Samples are in digital full scale here. Multiply by `kFullScaleVolts` where a
  level in volts matters, as `LampFilter.cpp` does.
- A switch that changes a coefficient crosses over in a few milliseconds
  (`StudioWah`, `LampFilter`), or it clicks.
- `tailSeconds()` follows the controls. A bell of 20 dB with a Q of 16 at 20 Hz rings for
  five seconds: take `ringSeconds()` and `bellSeconds()` of the targets, not a constant.
- The frame goes back to one channel only after equal inputs have given equal outputs for a
  second. A filter that sings or a detector with a long memory keeps its two channels.

### A circuit

Derive from `NetBlock` and write two functions: `describe()` lists the parts,
`adjust()` turns controls into resistances. `StepWah.cpp` is the shortest example.

- Every resistance that ever moves is `movable()` or `pot()`. Its nominal value
  is where the resting voltages are worked out, so give it one from the middle of
  its range. All else is `R`, `C`, `L`, `npn`, `diodePair`, `ota`, `opamp`,
  `opampWithRails`, `supply`, `input`, `output`.
- `opamp (plus, out, out)` is an ideal follower.
- Capacitors cannot move. Scaling every resistance of a filter by the same
  factor does the same (see `MirrorWah.cpp`).
- `adjust (net, t)` runs for every sample while a control moves; use
  `between (param, t)`, not `value()`, or the steps are audible. The wahs return 2 from
  `pace()`: what the steps leave lies around 24 kHz, and a moving
  treadle adds 15 to 65 % to the cost, half of what it did at every sample. With many movable resistors return 4 or 16.
- Make a resistor `movable()` only if it moves: each one makes every move of the others dearer.
- A block that moves by itself returns true from `restless()`.
- No more than 8 device ports: a transistor takes two, everything else one. Split
  a larger circuit where a buffer isolates two halves.
- Cost, measured with MSVC on the build machine at 48 kHz per side: linear
  network with 21 memories and 20 movable resistors 0.5 % of a core; two-transistor
  wah at 2x about 2 %.

Circuits the solver does not suit (ladder, photocell filter) are small classes of
their own with an implicit step solved by hand. Keep such physics in a header, so
that a test can look at a detector or a lamp without going through the block.

## Tests

`FilterTestTools.h` has `Subject` (a block with parameters by name), `Response`
(impulse response, gain at a frequency, peak with height and width), `aliasDb`,
`contract`. Expected numbers must not come from the code under test. In use so far:
the specification's own solver, transfer functions written down in the test, closed
solutions of a single stage, and `core/Circuit` fed with a second copy of the parts.

- `Response` needs a block that stands still, and a small impulse: 2e-3 of full
  scale, less where the gain is above 30 dB.
- The specification read its widths on a grid of 0.2 %, which makes a narrow Q up to
  5 % too small. `Peak::q` does the same on purpose; `Peak::exactQ` does not.
- The trapezoidal rule bends the frequency axis: compare with
  `tan (pi f / fs)` instead of `pi f / fs` above a tenth of the inner rate.
- Plant one wrong value and see the test fail before calling it done.
- `contract()` also checks what only shows after a while: no jump on the right side when both
  sides play the same again, nothing left over from another sampling rate, and a tail that is
  over when `tailSeconds()` says so, at random settings.
- `noteSweep()` plays strings at a given level and says by how many octaves the filter falls
  within a note. A follower whose defaults give zero is of no use, whatever its level is.

## Decisions that differ from the specification

| Block | Specification | Built | Reason |
|---|---|---|---|
| most | Level defaults to 0 dB | -12 to +16 dB | the guide asks for a default within 3 dB of bypass |
| filter.env-opto | Gain defaults to 6; the output follows the input stage | 1; its loss below unity is given back | with strings at -18 dBFS the lamp stays at full brightness from Gain 2 on: the filter opened and stood still. Without the make-up Gain 1 would be 17 dB too soft and the way back to 6 a shock |
| filter.env-ladder | Amount 4.5, Drive 5, Cutoff 2.5, Level ends at 12 dB | 8, 1, 4, 24 dB | the same: the follower was full all the time, and the cutoff could not get above 340 Hz |
| circuit wahs, wah-dark, wah-straight | - | Pedal Min, Pedal Max | the digital units that offer these wahs have both ends |
| filter.env-follow | eight controls | plus Freq Depth, Direction, Filter Gain | the source lists them; Sensitivity now says how loud, Depth how far. At Depth 10 nothing changes |
| filter.env-rack | fixed attack and release | Attack, Release | the source lists them; 4 and 60 ms are the former values |
| filter.resonator-bank | sides fixed | plus Spread, Direction | the source lists them; at 0 both sides carry all bands, like the hardware's mono jack |
| filter.acoustic-shimmer | one guitar | Mode: Standard, Jumbo, Enhanced, Piezo | the four modes of the pedal it follows, described by its maker in words |
| filter.eq-coil5 | 1 ohm in every coil | 15, 5, 4, 2 and 1 ohm | stated by a dealer for the original coils; the lowest band loses 0.2 dB |
| filter.wah-lowkeep | peak height open | 11 dB above the crossover | same |
| filter.mirror-wah | pot travels to 1 k | 4.5 k at both ends, with a rest there | only then do both centres mirror each other (correlation -0.91) |
| filter.dice | Speed without tempo sync | with tempo sync | rule of the guide |
| filter.wah-buffered | input impedance 750 k | 990 k, not audible | the source is ideal; the bias resistors alone give 990 k |
| filter.wah-buffered | coil of 302 ohm, 33 k across it, sweep to 1.6 kHz, audio pot | 40 ohm, 20 k (33 k and the losses of the core), 2.2 kHz, 23 % of the track in the middle | a GCB-95 measured at three places (464, 838, 2252 Hz; Q 9.4, 4.0, 1.9) and the maker's chart (350 Hz to 2.2 kHz); see Tests/RealFilterTest.cpp |
| filter.resonator-bank | Rate from 0 to 10 | 0.5 to 20 steps per second, with tempo sync | its original takes a tempo too, and that needs real units |
| filter.lfo-pulse | four poles are mono | stereo | nothing is gained by throwing one side away; the note says so |
| filter.env-rack | one elliptic section at 18 kHz | two | one section hardly stops anything between 18 and 24 kHz |
| filter.eq-coil5 | flat within 0.1 dB from 20 Hz | -0.26 dB at 20 Hz, 0.1 dB from 40 Hz | the coupling capacitor of the parts list, 0.1 uF into 320 k |
| filter.eq-gyrator10, filter.eq-coil5 | netlist at 2x | solved by hand at 4x | half the cost, and 0.05 instead of 0.4 dB off up to 9 kHz |
| filter.guitar-recast | types 1 and 2 change the level by 3 dB | 2.5 dB | type 1 is the default and has to stay within 3 dB of bypass |
| filter.guitar-recast | half tone built on the single coil | on two single coils in parallel, 5.26 kHz | the specification's own table has that pair; it is what the switch position does |
| filter.tube-talk | Position only in Pedal mode | also the place the four patterns return to | a pedal that does nothing in four of five modes helps nobody; at 0 nothing changes |
| filter.vowel-pluck | Speed without tempo sync | with tempo sync | rule of the guide |
| filter.acoustic-shimmer | mono or stereo not said | left hears the 6 ms delay, right the 9 ms one | added up in one channel, two opposite sweeps cancel the pitch movement that the specification asks for |

Open values that are ours: the lamp resistor and photocell of `filter.env-opto`; in
`filter.env-ladder` the output gain, the rectifier's equal gain on both half-waves
and five octaves for a full envelope (a dealer's data sheet, not a drawing).

## State

All 58 blocks of the specification are done. 1 to 20 are described by the parts above.

## Values checked against a second source

Read again from pages or drawings the specification does not use, or a second time from the drawing:

| Block | What agrees | Source |
|---|---|---|
| wah-ring, wah-cup, wah-cube | 68 k, 10 nF twice, 220 nF twice, 4 uF, 33 k or 100 k across the coil, 500 mH nominal | fuzzcentral.ssguitar.com/mccoy.php; Roland's EX-4 and GX manuals name the V846 and the 1970s Cry Baby |
| wah-buffered | 390 ohm against 470 in the Vox, 68 k, 33 k, 1.5 k, 10 nF | stinkfoot.se/archives/549 |
| wah-bright | 510 ohm with the MPSA18, 33 k, 1.5 k, 10 nF | music-electronics-forum.com and stinkfoot.se, by a search |
| wah-wide | every part of the wah section and where it goes, traced again on the stripboard layout | layout of the specification |
| wah-bassq | 180 Hz to 1.8 kHz, up to 20 dB of boost | Sweetwater's comparison chart, Dunlop's manual. The 25 and 32 dB at the centre were not found again |
| env-opto | all resistors, capacitors and both pots; the rectifier's 1 M and the 47 k bleed | parts list of the replica at generalguitargadgets.com (Neutron) |
| dice | all parts of filter, detector and output; the replica's clock has other values for the same range | parts list of the replica at generalguitargadgets.com |
| env-ladder | 27 values paired with their part numbers, and the first voltage of the bias chain | text layer of the factory drawing |
| resonator-bank | both sets of centres, LFO range, odd left and even right | Wikipedia; Moog's manual |
| eq-coil5 | all five coils and their bands | tubeampdoctor.com, spare parts |
| eq-bass4 | corners, six mid centres, 12 dB | Darkglass B7K Ultra manual |
| eq-bass7, eq-tone3, lfo-pulse | centres; Mid Freq; 0.1 to 100 Hz and 12 octaves | manuals of GT-1B, ME-90B and Filter Factory |
| guitar-recast, bass-recast | 2.2 and 4.2 H (second page of the same measurements), 3.6 and 6.0 H | planetz.com; Lemme's article |
| upright-bass | top mode at 110 Hz | Brown, dissertation 2004 |
| bass-flanger | 100 ms to 16 s per cycle | modulargrid.net. The delay of 0.5 to 6.5 ms was not found again |

Not found again anywhere: the drawings behind wah-low, step-wah, eq-gyrator10 and the resistors of resonator-bank.

## Wahs that are close relatives

With the level matched and the treadle of one put where it fits the other best, the curves of wah-ring,
wah-cube, wah-cup and wah-bright differ by 0.3 to 0.8 dB rms from 80 Hz to 8 kHz. That is the hardware: one circuit
with another coil, pot curve, emitter resistor and end stops. At the same treadle position the two pot curves make
3.5 to 4 dB; ring and cup, which share a pot, stay 0.6 dB apart, and cube and bright 0.7 dB. Every other pair of wahs is at
least 0.9 dB apart at its closest.

## Blocks 21 to 39

Registered by `registerSweeps.cpp`. Sources and tests:

| Source | Blocks | Test |
|---|---|---|
| `ResonatorBank.cpp` | resonator-bank | `FilterTestLoom` |
| `SweepVoices.cpp` | env-touch, lfo-sweep | `FilterTestFollowers`, `FilterTestCycles` |
| `EnvelopeVoices.cpp` | env-follow, env-rack, env-bloom | `FilterTestFollowers` |
| `CycleVoices.cpp` | lfo-pulse, seven-orbits, parked | `FilterTestCycles` |
| `SliderEqs.cpp` | eq-gyrator10, eq-coil5 | `FilterTestSliders` |
| `GraphicEqs.cpp` | eq-bass6, eq-octave7, eq-bass7, eq-graphic10 | `FilterTestBands` |
| `ParametricEqs.cpp` | eq-bass4, eq-param6, slope-cut, eq-param2 | `FilterTestBands` |

- Three are circuits: the resonator bank, whose bells are the node equations of its op-amp
  filters, and the two slider equalisers. In those both ends of a slider sit at the same
  voltage while the amplifier works, so every band can be solved alone; at the rail two
  linear equations are left. `core/Circuit` with a second copy of the parts agrees within
  -100 dB (ten bands) and -74 dB (five bands, with coupling capacitors at the plain rate).
- Open in the resonator bank, and ours: gain of the drive stage (0 dB at 3, +28 dB at 10),
  output gain of the resonators (8 dB), 500 ohm for the switches, the envelope lengths, the
  resistor that shifts the low band, all step patterns.
- `EqDsp.h` meets the analogue curve at 0 Hz, at the centre and at half the rate. In between,
  below 20 kHz and at 48 kHz, 20 dB bands up to 5 kHz stay within 0.25 dB, 8 kHz within 0.8
  and 16 kHz within 1.2 dB, far down on their flanks.
- A filter that moves is measured with `trace()` in `FilterTestMotion.h`: small impulses on
  top of a pilot tone that keeps the detector busy, the pilot subtracted afterwards. Keep
  the pilot outside the range that is searched.
- `PickDetector` looks for the top of a wave between the samples. Without that the level
  flutters and folds harmonics into the filter (-73 instead of -100 dB in `filter.env-touch`).
- One detector moves both sides in the four env-* blocks here, and the resonator bank has
  one input like its original: `contract (id, true)`.
- `filter.lfo-pulse` sings by itself at Q 10, without any input, after about a second.

## Blocks 40 to 58

Done, registered by `registerVoicings.cpp`. Sources and tests:

| Source | Blocks | Test |
|---|---|---|
| `PlainTones.cpp` | eq-tone3, eq-quick3, eq-twinshelf, eq-param3, eq-tilt | `FilterTestTones` |
| `ToneShapes.cpp` | tone-contour, attack-enhancer | `FilterTestTones` |
| `VowelVoices.cpp` | vowel-shift, tube-talk, vowel-pluck | `FilterTestVowels` |
| `PickupRecasts.cpp` | guitar-recast, bass-recast | `FilterTestBodies` |
| `AcousticBodies.cpp` | acoustic-recast, acoustic-mic, body-blend, acoustic-shimmer, upright-bass | `FilterTestBodies` |
| `LowAnchor.cpp` | bass-chorus, bass-flanger | `FilterTestAnchors` |

- All nineteen are behavioural or utility. Published are control names, some ranges, the
  vowels, two inductances per instrument and the delay range of a flanger pedal. The notes
  say for each block which of its numbers are ours.
- `fitted (shape, rate)` solves for the gain at zero, at the centre and at a point near the
  top. The five plain equalisers run at twice the rate and stay within 0.01 dB of their
  formulas (`eq-tilt`, first order and at the plain rate, within 0.1 dB).
- Bodies: `modesOf (geometry)` solves two coupled oscillators and a stiffened plate. Read
  off its curve, frequency, width and level agree with the specification's separate solver.
  The block uses the modes themselves; a weak air mode is up to 1.1 % lower and 17 %
  narrower than it looks on the flank of the top mode.
- Direct sound plus modes of equal sign can only add. A body without direct sound gives
  every other mode the opposite sign, or it has holes between them.
- One detector moves both sides in vowel-shift and vowel-pluck, so `contract (id, true)`.
- Four blocks differ between left and right: body-blend (Wide), acoustic-shimmer,
  bass-chorus (Stereo 1 and 2), bass-flanger (Separation). `paired()` returns false there,
  because the frame does not hand the left side's memory over when it changes later on.
- The switch of a bass chorus or flanger never sums the inputs: each side delays its own.

## A fault in the core, reported

`CircuitEffect::process` copies a whole `Circuit` when a signal turns from mono to
stereo. `Circuit` holds a `std::map`, and with MSVC that copy allocates on the
audio thread (14 allocations for a wah). `NetBlock` does not have the problem.
