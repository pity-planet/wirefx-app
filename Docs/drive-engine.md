# The drive family's engine, and how to add a block

Everything lives in `Source/dsp/effects/drive/`.

| File | What it is |
|---|---|
| `Net.h/.cpp` | Circuit solver. Reads a netlist as text and runs it |
| `Parts.h` | Constants of every semiconductor, by the type written in a netlist |
| `Pedal.h/.cpp` | A block as data: text, controls, circuit. Does volts, oversampling, smooth knobs, silent switches, stereo |
| `Voice.h/.cpp` | Frame for the behavioural (closed digital) types, and `Curve` for clipping with little folding |
| `Shapes.h` | For behavioural types: clipping curves, Linkwitz-Riley splits, a level detector without ripple, `Ramp` |
| `Registers.h` | Four bands with a drive each, for the register-dependent types |
| `Desk.h` | Frame for behavioural types with controls of their own |
| `Valve.h` | A triode stage worked out beforehand: four to five times faster than in `Net` |
| `Borrowed.h` | Lets a block run another block of the family inside |
| `CoreDrive.h` | Frame for an engine of several parts or with more than one switch: the Mk3 Driver and the JB-2 run in it |
| `Four.h` | Four doubles at once: AVX2, NEON or plain C++ |
| `*Drives.cpp`, `*Distortions.cpp`, `*Voices.cpp`, `Boosts.cpp` and so on | The blocks, a few with a shared idea per file |
| `register.cpp` | The list of blocks, in the order of `research/specs/drive.json` |

`MossDrive.cpp` is the project's worked example. It uses `core/Circuit` and stays as it is.

## Adding a circuit

1. Take the block's `netlist` from `research/specs/drive.json`. The text format is the same.
   Several parts may share a line, separated by `;`. `#` starts a comment.
2. Write a function like this one, in the file it belongs to or in a new one:

   ```cpp
   void addFernDrive (Registry& r)
   {
       Pedal ("drive.fern", "Fern Drive", "maker and model, as a plain fact",
              "What is solved, what is simplified, what is ours.")
           .knob ("drive", "Drive", 5, { "DRIVE" })            // id, name, default 0..10, pots of the netlist
           .knob ("level", "Level", 9.4, { "LEVEL" })
           .choice ("clip", "Clipping", 0, { { "led", "Two LEDs" }, { "mixed", "LED + Silicon" } })
           .trimDb (2.0)                                       // only if Level 10 is not enough
           .oversampling (4)
           .circuit (R"(
   V VA va 0 9;  V VB vb 0 4.5;  IN in;  ...  [clip=led] D D3 0 j LEDRED;  ...  OUT out;
   )")
           .addTo (r);
   }
   ```

3. Declare and call it in `register.cpp`, at its place in the specification's order.
4. A missing device type goes into `Parts.h` with the constants of the specification.
5. Run the tests (below), then set the defaults and the oversampling by what they say.

`choice` uses the words of the netlist's `[name=word]`; the selector has the parameter's id unless a
fifth argument names it. With the words `off` and `on` it becomes a plain switch. `levelDb()` is a level in dB
behind the circuit and `blend()` a dry mix: ours, not the original's. A second `.circuit()` stands behind the
first one, `"2:DRIVE"` is a pot in it, and `engage()` takes one of them out of the chain (see Double Juniper).

### Parts

| Line | Part |
|---|---|
| `V name node 0 volts`, `IN node`, `OUT node` | Supply, input, output. Node `0` is ground |
| `R name a b 4.7k`, `C name a b 47n` | Values with p n u k M, or plain |
| `P name pin1 wiper pin3 100k A` | Pot; at 10 the wiper is at pin 3. Two equal nodes make a rheostat. Tapers A, B, C, and the symmetric S and W |
| `D name anode cathode type`, `Z name a b type` | Diode; two zeners back to back. Series and antiparallel diodes are joined by themselves |
| `Q name c b e type`, `J name d g s type`, `M name d g s type`, `T name p g k type` | Bipolar (also darlington and germanium with leakage), JFET, MOSFET with body diode, triode |
| `U name plus minus out type high low` | Op-amp: finite gain, bandwidth, slew rate, rails |
| `I name in out vdd vss type` | CMOS inverter |
| `X name p1 tap p2 s1 s2 type` | Transformer with a centre tap |

S and W tracks are slow at both ends and have half the resistance at the centre. The curve in between is our
assumption; the notes of the blocks concerned say so.

### Making it fast

The solver cuts the circuit by itself wherever nothing flows back: at op-amp inputs and outputs. Transistors have
to ask for it, because something always flows back a little:

| Write | Instead of | When |
|---|---|---|
| `QB` | `Q` | Emitter follower with its collector on a supply. The base current reaches the stage before it one step late |
| `JB` | `J` | JFET whose gate never conducts, not even with +12 dBu at the input |
| `R>` | `R` | `R> R57 v v1 4.7k`: the first node is so much stiffer (at most a fifth of the impedance behind it) that it may feel the current one step late. In series with a capacitor, put the resistor first. `R> W1 a a2 1` is a cut in a wire |
| `QL`, `JL` | `Q`, `J` | Output follower that stays in its straight range: only its tangent at rest is kept |

Every one of these has to be proven: `Subject::pedal().solveWhole (true)` before `prepare()` solves the text
without them, and `DriveTestContract` wants the difference below -50 dB. In doubt leave the plain part. Two that
looked safe and were not: a gyrator's follower (`QL`) runs out of bias current when the peak it makes is large,
and the gate of a stage on a low supply (`JB`) does conduct with a hot input.

`net().describe()` prints the pieces. One with three conducting devices costs about three with one.

### Oversampling

4x where the folding test passes, 8x otherwise. A piece whose only device is a diode or a pair hands on exact means
over each step instead of instants, which is worth 10 to 25 dB of folding, so it pays to have the clipper in a piece
of its own.

## Adding a behavioural block

Derive from `Voice` when the maker's common controls apply (Drive 0-120, Tone and Bottom +/-50, Level, Direct Mix,
Solo). The frame has the input high-pass, Bottom, Tone, the 7 kHz low-pass, Solo, Direct Mix and Level, with the
numbers under `designChoices` in the specification. A voice supplies `tune()`, `core()`, and filters in `before()`
and `after()`:

- build `EffectInfo` with `Voice::commonParams ("drive", "Drive", 50)` plus its own parameters, `Method::behavioural`,
  and a note that says which published facts it follows;
- clip through `Curve::process()` with one `Memory` per channel, set back in `resetVoice()`;
- tables are filled in `prepareVoice()`, nowhere else.

With `canShare` in its `Frame` and a `shareVoice()` a voice calculates one channel as long as both carry the same signal.

Types with other controls derive from `Desk<Channel>`. `Channel` is everything that belongs to one side and can be copied.
The block supplies `setUp()` (tables, off the audio thread), `tune()` (every 32 samples, for both channels), `clear()` and
`run()` (one sample), and a static `describe()` for `enter<Block> (registry)`. Knobs and switches glide; lists fade out, change
and fade in. In `tune (true)` every `Ramp` has to jump and every detector that `tune()` reads has to be at rest.

Two trips to the higher rate in a row are not the same as one: what folds just below the host's limit in the first comes back into
the audible range through the second curve. At the same settings Foundry's folding went from -51 to -76 dB with one trip.

Tube stages: a `static const ValveTable` per stage (50 ms each, once per program), a `Valve` per stage and rate, a `Path` for what
leads to its grid. A pot is part of the path of the stage behind it: its upper half in `series`, its lower half as `leak`. Against
`Net`, three stages in a row agree within 0.04 dB for small signals and 0.12 dB when driven 40 dB into clipping; harmonics above
-30 dBc are within 1.5 dB, two of 35 within 3 dB.

Composite types hold a `Borrowed` per block and hand it short pieces of sound. They cost what those blocks cost.

Types that fit none of the frames implement `Effect` themselves and can still use `Curve`. Where a behavioural block is built
around a circuit of this family, use a `Net` with a `State` per channel inside `core()`.

## Tests

`node scripts/drive-test-tables.js` rewrites `Tests/DriveTestTables.h` from the specification. It already holds the
numbers of all circuits, so a new block is compared as soon as it is registered and a program covers its place:

| Program | Checks |
|---|---|
| `DriveTestSolver` | Every kind of part against its formula, the cuts, the messages for mistakes in the text |
| `DriveTestTables1`, `2` | Resting voltages within 7.5 mV, small-signal gain within 0.25 dB. Next batch: `DriveTestTables3.cpp` with `checkTables (27, 40)` |
| `DriveTestLoud` | rms within 0.1 dB and harmonics within 1.2 dB at three levels. It stops after 26 blocks; give the next batch its own program |
| `DriveTestTheory` | Transfer functions worked out by hand, published tone ranges |
| `DriveTestContract` | Stereo, reset, block sizes, abuse, switches, and the shortcuts against the whole circuit |
| `DriveTestFolding` | Folded harmonics below -80 dB at the default settings |
| `DriveTestVoice` | The behavioural frame |
| `DriveTestMakerVoices`, `DriveTestLowEnds`, `DriveTestCharacters` | The behavioural types from Broad Distortion on: responses against formulas on paper (`DriveTestLate.h`) and every number of the specification |
| `DriveTestValves` | The fast triode stage against `Net`, both tube preamps as a whole against a hand calculation |
| `DriveTestLateContract`, `DriveTestLateFolding`, `DriveTestLateHolders`, `DriveTestAlley` | Contract, folding and tables for the same types; the composites have a program of their own |
| `DriveTestRelatives` | The BluesBreaker and its descendants, the Tumnus Deluxe, the Mk3 Driver, the JB-2, the Blues Disorder, the AfterShock and both positions of the ODR-1 BC: formulas by hand, every switch, the point of break-up, contract and folding |

The tables were calculated for the specification's control positions, which are not always our defaults: `apply()` sets
them. Every block ends in a first-order high-pass at 2 Hz, the coupling capacitor of whatever comes next.

Defaults: set Level so that `Bench --id drive.<name>` reports a level within 3 dB of bypass, close to 0 where the
circuit can. Originals that cannot reach it with Level at 10 get `trimDb()`, and the note says how much.

## Known limits

- Processor time, from `Bench` on a Ryzen 7 8745HS that was busy with other builds (Moss Drive on the core solver took
  7.8 % then). Under the guide's 6 %: Amber, Fern, Maple, Drizzle, Pebble, Gravel, both Junipers, Linen, Poppy, Heather
  and Birch, 1.6 to 4.6 %. About there: Slate, Shale, Brick, Clay and Ember, 6.2 to 7.6 %. Above: Basalt 10, Quartz 11,
  Flint 11, Canyon 14, Glacier 17, Thistle 20, Cedar 20, Monsoon 21, Granite 24 %. All of these but Canyon run at 8x
  because 4x folds too much. Splitting pieces further, or a cheaper way through a discrete op-amp, is where the time is.
- Resetting or throwing a switch solves the operating point again: 0.01 to 0.2 ms.
- Not modelled anywhere: noise, tolerance between parts, sagging batteries (Clay's supply resistor is modelled).
- No clang compiler was at hand, but clang-tidy from the Visual Studio build tools has clang's front end. It takes the types from
  Broad Distortion on, their tests, `Net`, `Voice` and `Pedal` without an error or a warning (`--checks=-*,clang-diagnostic-*,misc-unused-using-decls`,
  `-Wall -Wextra`), and for `--target=aarch64-pc-windows-msvc` as well. The NEON branch of `Four.h` has therefore been parsed, not run.
- The behavioural types from Broad Distortion on, on a machine with no time to spare: 1 to 2 % for one side, Register Bass 2.1,
  Boulder, Lagoon and Quarry 2.5 to 2.7, Alley 3.7, Workshop 4 to 5 with its lightest base sound, Cairn 5, Foundry 7 to 8, Delta 15 %.
- Delta folds as much as the circuit in its bands does when Turbo pushes it: up to -65 dB for a 1 kHz tone with Copper.
- Grid Crusher folds on purpose.
