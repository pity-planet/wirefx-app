# The delay family

Source: `Source/dsp/effects/delay/`, tests: `Tests/DelayTest*.cpp`, numbers:
`research/specs/delay.json`, coverage: `Docs/catalog/delay.json`.
`Docs/EFFECT_GUIDE.md` applies to everything here.

The first 16 blocks of the specification, `dusk` to `felt`, came with the parts described
below. Section 8 says what the other 32 are made from, section 9 what the second
third, `rack83` to `room`, added.

## 1. Adding a block

1. Write `MyBlock.cpp` in the family folder. Copy the shape of the closest
   existing block, not its sound:
   `ClearLine.cpp` (line per channel), `DriftDuck.cpp` (routings, sweep,
   ducking), `AmberLine.cpp` (compander and chain), `WornReel.cpp` (moving
   medium), `SlidingHead.cpp` or `LoopEcho.cpp` (netlists around a medium).
2. The class derives from `EchoBlock` and implements four functions:

   | Function | When | Rules |
   |---|---|---|
   | `setup()` | from `prepare()`, off the audio thread | the only place that allocates; `sampleRate()` is known |
   | `clear()` | from `reset()` | forget all sound; restart oscillators, noise, counters, gates |
   | `update (now)` | first block after `reset()`, and whenever a parameter or the tempo changed | `now` is true after a reset: nothing sounds, so jump instead of gliding |
   | `run (l, r, n)` | audio | no work that depends on the block size |

3. Read parameters with `value`, `share` (percent as 0..1), `choice`, `on`,
   `atMin`, `atMax`, and the time with `timeMs (time, note)`. The `enum Param`
   has to be in the order of the table in `info.params`.
4. Build the table with the helpers in `EchoBlock.h` (`timeParam`, `mixParam`,
   `noteParam`, ...). They carry the ids, ranges and skews that the
   specification uses for several blocks.
5. Add `void addMyBlock (Registry&)` at the end of the file, and its
   declaration and call to `register.cpp`, in the order of the specification.
6. `tailSeconds()` is `loopTail (seconds, loop gain)`.
7. Write the checks, see section 6. Update the coverage map.

## 2. What is in the folder

| File | Contents |
|---|---|
| `EchoBlock.h` | the frame, note values, parameter helpers, `Glide`, mix law, `loopTail`, `loopLimit`, `Rails`, `Ducker`, `StereoGate` |
| `Lines.h` | `Line`, `FadeTap`, `Intake`, `Cut`, `Shelf`, `Sweep`, `Balance` |
| `Bucket.h` | `Bucket` (clocked chain), `Compander` |
| `Tape.h/.cpp` | `Track`, `Motor`, `Unsteady`, `Pen`, `HeadShape`, `Head`, `Hiss`, `Contact` |
| `Net.h/.cpp` | circuit solver with full and linearised devices |
| `Pitch.h/.cpp` | `Shifter`, `Tracker` |
| `Space.h` | `Smear` (all-pass), `Tank<4>`, `Tank<8>` |
| `Swell.h` | `Onset`, `Swell` |
| `*Circuit.h` | netlists with component values, shared by block and test |

## 3. What the time knob does

Every block names one of these behaviours in its `timeKnob` field.

| Convention | Use | What happens |
|---|---|---|
| fade | `FadeTap` on a `Line` | a second place fades in within 40 ms, no pitch bend; without a sweep it rests on whole samples |
| clock | `Bucket` with a `Glide` on the seconds | stored sound changes pitch at once |
| speed | `Motor` and `Track::advance (step)` | everything on the medium glides; pitch is speed now over speed when recorded |
| head | `Track::advance (step, ahead)` with a slider | only what is recorded during the move is bent, heard one delay later |
| resample | `Words` (section 9), driven like a medium: `1 / time` passes per second | stored sound bends for one pass |

A block that writes after reading in the same sample is one sample longer than
the place it reads: pass `samples - 1` to the tap.

## 4. Loops

- `line.write (x + loopLimit (feedback * w))`. The limiter leaves everything
  below -1 dBFS alone, so 100 % holds without loss. Only the returning part is
  limited; the first repeat stays clean at any level.
- A filter in the loop has to be exactly absent at the end of its travel. `Cut`
  and `Shelf` are.
- A lifted band raises the loop gain. Either divide the feedback by the lift
  (`FeltEcho`) or stop it at the inverse of the peak (`shelvesPeak`, `ClearLine`).
- Several heads or taps in one loop arrive together at low frequencies: divide
  by their number.
- `Line` reads between samples with 32 points; 15 kHz lose less than 0.3 dB in
  100 passes. The core's `DelayLine::read` does not hold up in loops.
- Ducking in front of a line goes through `Intake`, which waits 3 ms for the
  gain without making the echo late. `Ducker` alone lets an attack through.

## 5. Machines solved from component values

Cut the circuit where the medium, the chip or an op-amp output separates two
halves. One `Net` per part, described in a `*Circuit.h`.

- `Use::full` for a device that can clip in use, `Use::smallSignal` for the
  rest: the operating point is solved with all curves, then the tangent is kept.
  Say in the note which is which. A linear part costs 0.1 to 0.3 % of a core, a
  full device 0.4 to 0.8 % at 48 kHz.
- Where a cut takes away a load, leave the load in the first part (see the input
  resistance of Q3 in `SlideCircuit::preamp`).
- `input (node, bias)` gives a source its resting voltage; outputs are measured
  from rest, so a netlist without input is silent from the first sample.
- Op-amps are ideal; put `Rails` on their output.
- `setPot` rebuilds the matrices at the next sample. Move pots every
  `kFilterStep` samples, never per sample.
- What bends most runs at 2 x together with the curve of the medium, between
  `dsp::HalfBand<12>` filters (`SlidingHead`, `SteelDrum`). Their delay is
  `Pen::kLag`.
- `StereoGate` tells when a second channel is needed. Copying a channel does not
  allocate and frees nothing.
- Trims without a printed setting are set by a printed procedure, and the
  comment says which.

### Media

`Track` stores each sample with its place. `play (head, distance)` finds what has
arrived; the distance unit is free. `HeadShape` has spacing, thickness and gap
losses at the present speed as one symmetrical filter, `Out::voltage` includes the
6 dB per octave of a real head. Subtract
`step * (shape.lag() + Pen::kLag + 1)` from every distance and the time on the
dial is exact.

`Unsteady::dial` maps Wow and Flutter: 30 % is 0.1 % rms, 100 % is 1 % rms.

## 6. Tests

`DelayTestTools.h` has signals, measurements and `common (id, limits)`, which
covers the common checks of the specification: silence, `reset()`, equal runs,
level, CPU, 44.1 / 48 / 96 kHz, and 20 s with every control at its maximum.
`DelayTestCircuit.h` adds gains of single netlists, the point where a loop starts
by itself, and A-weighted noise.

- Reference numbers come from the specification, a formula in the test, or a
  tool that shares no code with the plugin.
- Time with `firstRepeatMs` (one-sample pulse); machines with hiss with
  `burstRepeatMs` (30 ms of 1 kHz).
- Programs: Engine (parts), Digital (clear, driftduck, ripple, chorale, tilt,
  felt), Behaved (amber, reel, oilcan), Buckets (dusk, longbucket), Loops (orbit,
  quadloop), Slides (slide, valveslide), Drum. Each takes less than half a minute.
- The bench of the project (`Tests/Bench.cpp`) finds other things: allocations,
  subnormal numbers, controls that do nothing. Run it as well.

## 7. Where the code departs from the specification

| Block | Specification | Built | Why |
|---|---|---|---|
| bucket chain | store at 2 x clock, band-limited read-out | samples at the clock itself, held output, folding | that is what the chip does, and the specification asks for treble that folds back at 3.4 kHz |
| dusk, longbucket | Noise 100 % is the data sheet | 50 % is the data sheet, 100 % is 30 dB more | behind the compander the data sheet's noise is inaudible, so the dial did nothing |
| slide | dry sound -3 dB at 17.6 kHz | -3 dB at 4.2 kHz | the drawing ties the 2 nF of the record trimmer to the FET's output; the reference left that load out. The stage alone still gives 17.6 kHz and is tested |
| slide | Echo Volume 4, Mix 50 % | 1 and 30 % | runaway before the end of Sustain makes the echo 10 dB louder than the input; defaults have to stay within 3 dB of bypass |
| valveslide | Output Trim -6 dB | -9 dB | same rule |
| valveslide | plates of V2 at 92 and 82 V | 117 and 123 V | the drawing contradicts itself: 82 V over 100k is 0.83 mA, 0.8 V over 2.2k is 0.36 mA. The cathodes agree |
| drum | output cathode 150 V | about 38 V | no 12AX7 with 1.5k carries 3 mA; all other printed voltages are met |
| drum | playback stage -24.6 dB at 5 kHz | -20.8 dB | the reference assumed 75k of plate resistance, the printed plate voltage means about 45k |
| slide, valveslide, drum | 4 x for tubes, preamp and record stage | 2 x | at -20 dBFS nothing folds above -80 dB; 4 x would double the cost of the most expensive blocks |
| amber | 2 x for the soft ceiling | in the chain, at its own clock | the chain is where a bucket brigade clips |

`ramp` of `delay.orbit` only acts while the time moves, so a measurement with
fixed knobs cannot see it.

## 8. The remaining blocks

| Block | Parts |
|---|---|
| rack83, converter, swelldigital | a resampling chain with rounding (new), `Cut`, `Swell`; triangle from `Sweep` |
| courtesy | `Line`, `FadeTap`, `Cut`; its own detector with attack and release |
| rewind, backhand | a ring with two backward readers (new, shared by both), `Onset` |
| volley, twin, lattice | `Line`, `FadeTap`, `Cut`; the matrix of `lattice` is divided by its largest singular value |
| halo, stair | `Shifter` (55 and 40 ms), `Smear`; take `latency()` off the line |
| harmony | `Tracker`, two `Shifter`s, three lines |
| aura, reverie, room, corona | `Tank`, `Smear`, `Line` |
| gyre, doubler | short `Line`s with `Sweep`; `doubler` uses `Track` for through-zero |
| fourshot, shards, tiles, catch, held | a captured piece read by grains (new, shared) |
| runaway | `Line`, `loopLimit` at -6 dBFS, clock behaviour with `Track` |
| taps, prism, euclid | one `Line`, many `FadeTap`s |
| sweep, phase, swelltape | `Track`, `Pen`, `HeadShape`, `Unsteady`, `dsp::Svf` |
| bubble | `Line` and one `dsp::Svf` behind the loop |
| swellbucket | `Swell`, `Compander`, `Bucket` and biquads fitted to the curve of `delay.dusk` |

## 9. The second third: `rack83` to `room`

Built from the parts above and from these, which any block may use:

| File | Contents |
|---|---|
| `Words.h` | `Words`: memory filled at the converter's own rate, read as a smooth line or as held steps; `StepShape`: edges of steps without folding |
| `Stage.h` | `Wait`, `DarkVoice`, `Steep` (eighth order), `Picture` (width and movement), `Dip` (changes a choice in silence), `SoftDucker`, `Insert`, `SlowHand`, `Tilt` |
| `Backward.h` | `Backward`: two readers that take turns walking into the past |
| `Fit.h` | `NoteShifter`, `FitShifter`: pitch shifters for echoes that have to be in time |

What was learned on the way:

- `Ducker::set` changes its depth at once, and turning Duck Pre or Post while something
  sounds clicks. `SoftDucker` glides. The blocks of the first third still use the plain one.
- `Shifter` swings by a whole grain around its `latency()`: a short note comes back up to
  20 ms off. `NoteShifter` jumps before its reader comes to an attack and lands so that
  the attack is heard on time: 0.7 ms off at +7 semitones, 1.1 at +12, 2.2 at -12.
- What a slow part delivers goes into the line at the place where it would have been in
  time: `Insert`. The place may move; it fades.
- Edges at equal power lift a wave by up to 3 dB where two pieces agree. Round a loop at
  100 % that adds up without end. The nearer the feedback comes to 100 %, the more the
  edges of `Backward` and `Shards` add up to one instead.
- A cloud at a loop gain near one needs `SlowHand`, not a limiter: a chord held for half a
  minute would come out as a square wave.
- Rounding in a loop keeps a trail alive for ever at the height of one step. While nothing
  is played, `RoughConverter` cuts off instead of rounding, `RackLine` below -100 dBFS.
- Anything that jumps in front of a line is heard one delay later. Change routings and
  voices in a `Dip`, on the way in as well as on the way out.

| Block | Specification | Built | Why |
|---|---|---|---|
| rewind, stair, shards | Mix 50, 40, 50 % | 42, 38, 45 % | defaults have to stay within 3 dB of bypass |
| rewind | "ends one stretch after the attack" | with Auto Trigger a stretch is half of Time | the turned attack then falls exactly one Time after the played one |
| courtesy | an invert switch in the topology, none in the table | `invert`, last in the table | the original has it |
| halo, stair | grains and waveform matching | the same, but the jumps also follow the attacks | see above |
| reverie | limited at -6 dBFS | slow gain to -8.4 dBFS, limiter at -6 dBFS behind it | see above |
| twin | Tape: wow and curve | and one pole at 6 kHz | without any loss of treble it is not tape |

Limits: below about 100 ms the shifted copy of `halo` comes later than the dial says,
below 23 to 26 ms the repeats of `stair` and `harmony` do. A shifter needs that long.

Tests: `DelayTestSecond{Converters,Pairs,Pitch,Clouds,Slices}.cpp` with
`DelayTestSecondTools.h`, whose `health()` replaces `common()`: it can hold a trigger,
compares block sizes, and moves every control under a tone to find clicks. With any
argument the programs leave `health()` out.
