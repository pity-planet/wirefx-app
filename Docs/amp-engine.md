# The amplifier engine, and how to add a block

Everything lives in `Source/dsp/effects/amp/`. Blocks 1 to 110 of `research/specs/amp.json` have a parts list
and are solved as circuits by the network described here. Blocks 111 to 127 have none: they are paths of
filters and curves (`Path*.h/.cpp`, `scripts/amp-path-tables.js`) and have nothing to do with the rest of this page.

| File | What it is |
|---|---|
| `Model.h` | An amplifier as data: `Part`, `Knob`, `Supply`, `BlockData`, and the functions that keep the tables readable |
| `Tables1.cpp` to `Tables3.cpp`, `TubeTable.cpp` | The blocks and the tube constants. Written by a script: never edit them |
| `Network.h/.cpp` | Solves a parts list sample by sample |
| `NetworkPlan.cpp` | Turns the parts list into the plan the solver works through |
| `NetworkDc.cpp` | Voltages without signal |
| `Tubes.h/.cpp`, `Simd.h`, `Constants.h` | Tube curves, four numbers at once (AVX2, NEON, plain), shared constants |
| `Supply.h/.cpp` | Rectifier, reservoir and filter chain, once per host sample |
| `SecondSide.h` | Second loudspeaker of a stereo combo: bucket-brigade delay and a power section of its own |
| `AmpBlock.cpp` | Makes an effect of all this: volts, oversampling, smooth knobs, switches, level, stereo |
| `register.cpp` | The list of tables |
| `scripts/amp-tables.js` | Writes the tables and the numbers of the tests from the specification |
| `scripts/amp-reference.js` | A second, independent solver in the frequency domain, for the numbers of the tests |
| `scripts/amp-trims.json` | Two measured level corrections per block |

## What happens to a sample

1. `AmpBlock` turns it into volts (full scale is 4.36 V) and raises the rate to 192 kHz.
2. `Network::step()` solves the whole amplifier, from the jack to the loudspeaker.
3. Once per host sample the supply learns which currents were drawn, and its new voltages are reached over the next steps.
4. The voltage at the loudspeaker is divided by the peak voltage at rated power and corrected by the level trim.
   With Power Amp off it is the voltage at the preamp output, divided by 30 V, with a trim of its own.

### The network

The amplifier is cut at the grids of its tubes. A grid passes the signal on and takes almost no current, so
each piece (a cluster, usually one or two tubes with everything around them) can be solved nearly by itself. Inside a
cluster the linear parts are worked out beforehand and only the tube currents are unknown. Every step runs twice through
the clusters:

- **predict**, from the loudspeaker to the input: how does each cluster answer to its grid, and what current does it draw there?
- **correct**, from the input to the loudspeaker: Newton steps with the real tube curves until nothing moves.

A feedback loop lies inside one cluster. Capacitances that cross a border are exact to first order. The option
`undivided` solves everything in one piece: slow, but the way to find out whether a deviation comes from the cuts.

Switches: a part exists only in the positions named by its `on()`. The operating point of every combination is
solved in `prepare()`. When a switch moves, a second voice starts from the new operating point with the signal of the old one
and is faded in over 10 ms.

### The supply

The first supply node of a block hangs on a rectifier with a source resistance (Sag scales it). Parts whose name
begins with `PS.` form the filter chain behind it. Supply nodes without a chain follow the first node with
0.35 s of delay. Blocks with fixed rails have no supply: they do not sag.

### Controls every block gets

`extraParams` of the specification asks for them: Power Amp, Master (when the original has none), Sag, Ripple, Hum, Bias, Bias Shift,
Level, and Load (real loudspeaker impedance or plain resistor) where there is an output transformer. They come after the
controls of the original.

## Adding a block

1. **Specification.** Add the block to `research/specs/amp.json`: `id`, `name`, `reference`, `method`, `params`, `values` (the parts),
   `taps` (preamp output and loudspeaker), `supply`, `extraParams`, `checks`. Where every value comes from belongs into its row.
   The value formats are described at the top of that file under `valueFormat` and `taperNote`.
2. **Range.** Raise the last number of `THIRDS` in `scripts/amp-tables.js` when the block comes after the present end.
3. **Generate:** `node scripts/amp-tables.js .` from the project folder. It stops with a message where it needs a decision. The
   lists at the top of the script hold those decisions:

   | List | Holds |
   |---|---|
   | `BEHIND_MASTER` | The part behind which the added master control sits, when it is not the input capacitor of the phase inverter |
   | `RATED` | Watts, when no published figure is a single number |
   | `EQUALISER` | Where a graphic equaliser sits |
   | `DEFAULTS` | Another default than that of the specification |
   | `NAMES_OF` | Another label, when the original prints the same word twice |
   | `CORRECTIONS`, `ADDITIONS` | Slips in the parts list, and things it only describes in words. An addition can add a sentence to the note |
   | `GRID_WIRES` | Grids with a side network that touches only grids, see below |
   | `LARGE_FILTERS` | Behavioural blocks whose preamp filters are 100 uF, see below |
   | `STEREO` | Combos with a second loudspeaker behind a chorus |
   | `LEVEL_SETTINGS` | Knob positions at which a drawing prints signal levels |

4. **Level.** Build and run the level test of the table with `--trims`, for example `AmpTestLevelsThree --trims`. It prints
   lines for `scripts/amp-trims.json`. Put them in, generate again, and run the test without the argument.
5. **Tests.** Extend the ranges in the small `AmpTest*.cpp` programs when the table grew, and run them (below).
6. **Catalogue.** Point the source models at the block in `Docs/catalog/amp.json`.

### Parts

| Function in `Model.h` | Part |
|---|---|
| `R C L V` | Resistor, capacitor, coil with winding resistance, fixed supply |
| `pot (ref, low, wiper, high, ...)`, `rheostat (ref, a, b, ...)` | With law and control; `inverse` runs backwards |
| `triode (ref, type, plate, grid, cathode)`, `pentode (..., screen)` | `type` is a name in the `tubes` list of the specification |
| `jfet`, `diode`, `clamp` | Square-law device, diode with saturation current and emission coefficient, two Zeners back to back |
| `opamp (ref, plus, minus, out, low, high)`, `gain (ref, from, to, factor)` | Outputs without source resistance; the op-amp has rails and finite bandwidth |
| `transformer`, `transformerSingle` | Output transformer: ratio, primary and leakage inductance, winding resistance, core saturation |
| `master` | The added master control: a lossless ratio, so it does not change the tone |

Node `0` is ground, `in` the jack, `spk` the loudspeaker.

### Things that went wrong before

- **Parallel output tubes.** The specification lists grid and screen resistors with the value printed at each tube.
  The script divides them by `perTubeOnOriginal`, because one row carries the current of all tubes.
- **Two ideal gains at one node** under different switch positions average each other. Use one gain and a contact of 1 ohm.
- **A side network that hangs only on a grid** ends up in a cluster of its own and loses accuracy (up to 6 dB at 5 kHz). List the
  grid in `GRID_WIRES`: a wire of 1 ohm keeps the network with its driver.
- **A node that changes its driver with a switch** needs two names, one for each place.
- **Motorboating.** Three or more stages on one 22 uF filter feed back through the supply and howl below 100 Hz. Real
  amplifiers do that too when the filters are small. In behavioural blocks the filters are ours, so make them larger.
- **A capacitor turned by a knob:** move its foot with an ideal gain that follows a share of the voltage at its head.
  See `amp.build-your-own`.
- **Two forward diodes in series against each other** never conduct. For Zeners use `clamp`.
- **Transistor outputs** clip with a corner. Choose defaults at which a normal guitar stays below the rails.
- **A listed knob that does nothing,** or that silences the amplifier at one end, is a mistake in the parts list. The general bench
  (`Bench --id amp.name`) finds both.

## Tests

`One`, `Two` and `Three` stand for blocks 1 to 43, 44 to 85 and 86 to 110. Each program takes up to a minute.

| Program | Compares |
|---|---|
| `AmpTest*Rest` | Operating points, idle currents, feedback, printed levels: against the specification and the reference solver |
| `AmpTest*Gain?` | Small-signal response at every listed setting, within 0.25 dB of the reference solver, and no solver failures |
| `AmpTest*Power?` | Sine power where the output grids begin to draw current, against load line and rating |
| `AmpTestLevels*` | Default setting against bypass, in rms and with the ear's weighting, with and without power section |
| `AmpTest*Ends?` | Every control at both ends, every switch position, everything up: it sounds, stays bounded, falls quiet, always finds a solution |
| `AmpTestChorus` | The stereo combo: delay, sweep, pitch, balance and switching of its chorus and vibrato |

The reference solver shares only the published tube equations with the engine. To ask it something:

```
node scripts/amp-reference.js . amp.master-lead-100 spk gain=5 treble=8 100 1000 5000
```

It reads the plain parts list of the specification, without the corrections and additions of `amp-tables.js`.

For new code, try the test once with a wrong value: a slope resistor changed by 20 % has to fail `AmpTest*Gain?`.

## Limits

- One rectifier per block. A second high-voltage winding can only follow the first supply node.
- One output transformer, at most 64 currents, 8 loads and 7 inputs per cluster, 10 supply nodes, 3 switch conditions per part,
  1 condition for a supply.
- Transistor power amplifiers are an ideal gain with rails and a limited bandwidth, not solved transistor by transistor.
- Reverb and tremolo of the originals are separate blocks. No noise is added.
- The host rate decides the oversampling: the network always runs near 192 kHz.

## Amplifiers with several channels

`LaneAmp.h/.cpp` plays a parts list with everything around it that a whole amplifier needs; `LaneRapture.cpp`, `LaneBritish.cpp`,
`LaneCascades.cpp`, `LaneThree.cpp`, `LaneStriped.cpp`, `LaneBlackCombo.cpp` and `LaneChapel.cpp` are such lists, written by hand and not by the script. They use the network, the supply and the tubes
described above. What is different:

- Every channel has its own dials. Behind the front there are inner switches (their ids begin with `_`, the app never sees them). `derive`
  works them out from the front, and the parts ask only for those, so that a switch of a channel that is not played moves nothing.
- `moves` names the switches that change the voltages at rest. Only their places are solved in `prepare()`: every switch more multiplies them.
- `Tank` puts springs into the amplifier: driver and recovery tube as curves along their load lines, the coils of `reverb/Springs.h`, and
  the recovery plate as a supply node (`RV.S`) that moves. The reverb dial and what follows it are parts of the list.
- Where the tube behind the springs shares a cathode with others it is one of the list: `Tank::recovery` has no tube then, and `into` stands for
  its grid.
- A reverb that no tube drives is a `Chamber` (`Tank::make`): current drive into short or long springs, or a digital room, with the dials of all
  channels, from a tap in the circuit to the voltage of its last amplifier (`LaneTwinLead.cpp`, `LaneQuadLead.cpp`, `LaneNineties.cpp`; checked in
  `Tests/LaneMarshallTest.cpp`). A capacitor below 9 nF at a supply node counts as one to ground, so what comes back through less needs a
  node of its own in between.
- Two operational amplifiers with one output are one `opamp` in the list, and the switch changes what hangs on it: an output that two of them
  hold has two equations.
- `Shake` puts a tremolo or a vibrato into it. The oscillator and what it drives are solved from their parts beside the signal, two thousand
  times a second (`LaneSweep.h`), and reach into the circuit in one of two ways: as the voltages of supply nodes behind their coupling
  capacitors (`into`), or as a photocell. The cell is a fixed resistor to a supply node (`foot`) whose voltage is worked out for every step
  so that the current is that of the cell. What the circuit answers there within one step is measured in `prepare()` for every place of the
  dial. `Tests/LaneSweepTest.cpp` measures the outcome.
- Channels that never play together may use the same node names: the solver then has one place for both, and every place costs time.
- `LaneLoudness.cpp`, `LaneBreaker.cpp`, `LaneEighteen.cpp` and `LaneSplit.cpp` are Marshalls. Their tremolos swing in `LaneThrob.h`: one moves the gate of a field effect
  transistor (a `jfet` with a negative current is one of the other polarity), one the plate supply and the cathode of the first stage. A supply whose name
  begins with `SW.` may be moved however low it lies. The chain of filters (`PS.`) knows no switches: an amplifier with two builds has one chain.
- Many stages on one supply filter motorboat once everything stands at 10. `Tests/LaneAmpTest.cpp` turns everything up and waits for silence.
- `LaneTripleLead.cpp`, `LaneRackFour.cpp`, `LaneMajor.cpp`, `LaneTwoRange.cpp` and `LaneHybrid.cpp` are Marshalls too (checked in `Tests/LaneMarshallTwoTest.cpp`). A dial of the front whose
  range is not 0 to 10 says so in `LaneData::ranges`; the circuit still turns from 0 to 10. A preamplifier without power section names its output in `speaker`, and `ratedWatts`
  says how many volts are full scale. Screens on taps of the transformer: a `gain` of 1 from the plate and two resistors to the middle of the winding (`LaneMajor.cpp`). Feedback from the
  current of the loudspeaker: the difference over a small resistor, from two gains (`LaneHybrid.cpp`).
- `LaneTwoBoosts.cpp`, `LaneStill.cpp`, `LaneHarvest.cpp`, `LaneSixCurves.cpp` are bass preamplifiers and direct boxes, without a loudspeaker and mostly without a `Supply` (fixed voltages: no sag, no
  ripple). A pickup of 10k stands in front of the jack. Where the output transformer of such a block can fill up, `LaneData::core` says at how many volt seconds of the secondary. A direct box whose dial loads the transformer is a `rheostat`
  across the secondary. A switch that would leave an ideal `gain` hanging needs a contact of 1 ohm behind it (`LaneStill.cpp`). `Tests/BassPreampsTest.cpp` holds them against the figures of the makers.
- A block that is only a part of such an amplifier is named in `replacedBy()` (Source/plugin/Kinds.cpp): it opens as before and is in no list.
- `TwoCone.h/.cpp` is no lane: a transistor combo with one input and two outputs that differ (Roland JC-120UT). It cuts the amplifier at its emitter
  followers into three lists (channel 1, channel 2, and where everything meets), so that a channel nobody plays costs nothing. What comes from outside a list
  is the voltage of a supply node: its name begins with `SW.` and the list needs a `Supply`, or the solver keeps it still. The switches are transistors in
  the original and slide here between two resistances, in decades, instead of being faded. The delayed side, the oscillator with its clock, the tank and the
  two power amplifiers on one supply are code beside the lists. `Tests/TwoConeTest.cpp` measures it.
