# Writing an effect block

`Source/dsp/effects/drive/MossDrive.cpp` is the worked example and
`Tests/MossDriveTest.cpp` shows how it is checked.

## 1. Choose the method honestly

| Method | Use it when | What the note must say |
|---|---|---|
| `circuit` | The schematic and its component values are public | What was solved, and every part that was simplified or left out |
| `behavioural` | The original is a closed digital algorithm, or its values are unknown | Which published controls, ranges and characteristics it follows |
| `utility` | Nothing is being modelled | Nothing, unless there is a limit to know about |

Never label a block `circuit` because it contains a diode curve. The netlist
has to contain the original's stages with their values. If a value is a guess,
the note says so. If the schematic cannot be found, the block is `behavioural`.

Component values are facts and may be used. Code, text, artwork, presets,
impulse responses and samples from other people may not.

## 2. Two blocks that sound the same are one block with a bug

Models that differ in the original differ here for the original's reason:
another clipping device, another tone network, another op-amp, another bias.
Where two source models really are the same circuit, make one block and let the
catalogue point both names at it. Do not add a renamed copy.

## 3. Files

- One `.cpp` per block or per small group with a shared topology, in
  `Source/dsp/effects/<family>/`.
- `Source/dsp/effects/<family>/register.h` declares
  `void register<Family> (Registry&)`.
- `Tests/<Family>Test.cpp` holds the checks for that family.

## 4. Identity

- `id`: `<family>.<short-name>`, never changed once used in a preset.
- `name`: our own. Not the product's name, not a pun on it that needs the
  product to make sense.
- `reference`: maker and model as a plain fact, or empty.

## 5. Parameters

- Knobs of a circuit run 0 to 10, like the pedal. Everything else uses real
  units: Hz, ms, dB, percent, semitones.
- The first six are the ones a player reaches for first: they land on the
  encoders.
- Keep the original's controls and add extras after them, not between them.
- `tempoSync` on every time and rate.
- Use the taper of the original pot when it is known.
- Defaults give a usable sound within 3 dB of bypass for a -18 dBFS guitar
  signal. A fuzz that is loud by nature gets its level control turned down.

## 6. Sound

- Digital full scale is +12 dBu, 4.36 V (`kFullScaleVolts`). Circuits receive
  real volts, so the drive range comes out right by itself.
- Everything nonlinear is oversampled: 2x for gentle curves, 4x for clipping,
  8x for fuzz with hard edges and for octave-up. Alias products of a 1 kHz tone
  stay below -80 dB relative to the fundamental at normal settings.
- Modulated delays use the cubic read. Rates and depths are smoothed, times
  glide the way the original does: a tape machine bends pitch, a digital delay
  crossfades.
- Bucket-brigade delays have the companding, the clock-dependent filters and
  the noise of the type. Tape has wow, flutter, saturation and head bump.
- Stereo effects are stereo on purpose, and mono in stays centred when the
  original is mono.
- `reset()` leaves no memory of earlier sound. `tailSeconds()` is true.

## 7. Speed

One core of the target runs a whole rig. A block at 48 kHz should stay under
2 % of a desktop core, a circuit block under 6 %. To get there:

- split a circuit where an op-amp output or a buffer isolates two halves;
- treat transistor buffers that never clip as ideal followers, and say so;
- use `diodePair`, which costs one port, not two diodes.

### On the audio thread

No static object inside a function that `process()`, `reset()` or
`setParameter()` can reach, not even one that was built earlier: MSVC takes a
lock for it the first time each new thread passes. Use an `inline` object at
namespace scope or a member filled in `prepare()`. `Tests/SystemTest.cpp`
names the blocks that break this.

## 8. Checks

Compare with an answer that does not come from the code being tested:

- small-signal response against a transfer function solved by hand, within
  0.25 dB at low, middle and high control positions;
- operating points against the schematic's voltages where they are published;
- clipping levels against the device's forward voltage or the supply rail;
- modulation rate, depth and delay time against the parameter's unit;
- reverb decay against the RT60 on the display;
- compressors against their static curve and time constants;
- pitch accuracy in cents and latency in samples.

THD in percent is a poor check for circuits that add the clean signal to the
clipped one: it falls again at high level. Look at the harmonic levels.

The test must fail when the block is wrong. Try it once with a wrong component
value. `solverStats().failures` is zero in every test.
