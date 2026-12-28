# The cabinet engine

Every block in `Source/dsp/effects/cab` calculates its impulse response from
driver, box, position and microphone data. Nothing is captured, loaded or copied.
The equations and all numbers, each with its source, are in
`research/specs/cab.json`; `responseSteps` there are the steps named below.

## Built so far

All 124 blocks of the specification: 91 cabinets, four blocks with stored voices, the
matching cabinet, the file player, 25 microphones, the ideal microphone and a pair.

## Files

| File | What it holds |
|---|---|
| `Data.h` | Structures: `Driver`, `Microphone`, `Cabinet` |
| `Drivers.cpp`, `Microphones.cpp` | All 61 drivers and 30 microphones. Written by `scripts/cab-data.js`; do not edit |
| `Cabinets1.cpp`, `Cabinets2.cpp`, `Cabinets4.cpp` | One row per block: guitar cabinets with one, two and four drivers |
| `NeutralCabinets.cpp` | Four more closed 4x12, and a neutral cabinet of every usual size |
| `BassCabinets1.cpp`, `BassCabinets2.cpp` | Bass cabinets, blocks 58 to 82 and 83 to 90 |
| `Voices.cpp` | Bass cabinets with stored settings, `cab.voice-*` |
| `MatchingCabinet.cpp` | `cab.matched`: 21 of the cabinets behind one control |
| `SoloMicrophones.cpp` | Microphones without a cabinet, `cab.mic-*`, and the switches of the originals |
| `FilePlayer.cpp` | `cab.file-loader` |
| `Model.*` | Steps 1 to 5: one driver type in one box, and the room |
| `Builder.*` | Steps 6 to 14 and two microphones, done in small portions on the audio thread |
| `Player.h` | Convolution without delay, three response slots, cross-fade |
| `Output.h` | What comes after the convolution: both cuts, Mix, Level |
| `CabBlock.*` | The effect: `CabBlock` for any calculated block, `CabinetBlock` with the common controls |
| `Fourier.h` | Real transform that can be done in portions |

## How a change becomes sound

1. `setParameter()` stores the value.
2. At the end of the next 64 samples `describe()` fills a `Scene` with up to four
   `Setup`s: two microphones, each in front of one or two driver types.
3. The `Builder` calculates only the setups that changed, 1/32 of the work per
   64 samples (43 ms; 85 ms when four responses change at once).
4. The new response fades in over 30 ms. All responses share one history of the
   input, so the new one sounds as if it had always been there. A setting that
   moves again meanwhile waits: a turning dial is a chain of cross-fades.

`prepare()` and `reset()` calculate at once instead. That takes about 0.6 ms per
response, so call `reset()` on the audio thread only in an emergency.

At other sample rates the partition, the transform and the response grow with the
rate; the response always lasts 42.7 ms or a little more.

The phase that belongs to a magnitude depends on all of it, up to half the sample rate.
A horn next to a cone, or two microphones, would add up differently at every rate. So at
88.2 kHz and more the phase comes from the band of 44.1 or 48 kHz, and one low-pass that
all parts share removes what is repeated above it (`Builder::prepareBand()`). 96 and
192 kHz agree with 48 kHz within 0.05 dB. 44.1 and 88.2 kHz agree within 0.06 dB RMS;
on the slope of a cancellation up to 1.4 dB were measured.

## Adding a cabinet

1. `node scripts/cab-data.js rows cab.even-412` prints the row. Paste it into the
   file with the same number of drivers, or start a new file for the bass cabinets
   with a function of its own and call it in `register.cpp`. Keep the order of the
   specification.
2. Rewrite `.note`. Product names may appear only in `.reference`. Leave out what
   is added by itself: that the response is calculated, how sure the driver's data
   are (`Origin`), that the openness of a back is an estimate, that the model is
   linear. Do say it when the tuning of a port, the size or the type of the box is
   an estimate; `components` in the specification tells.
3. Set `.level`, see below.
4. Give the new blocks a test program: `built()`, `tables()`, `differences()` and
   `identity()` of `Tests/CabTestMeasure.h` with `cabinetsFrom (first, count)`, as in
   `Tests/CabTestSecondTables.cpp`. The answers of all 91 cabinets are in
   `Tests/CabTestData.h`.

These fields bring their own control or behaviour:

| Field | Effect |
|---|---|
| `.lined = true` | bass cabinet: weaker standing waves, category Bass Cabinet |
| `.sections` | chambers, or cabinets, one above the other with a wall between them; `.litres` is all of them together |
| `.hornFrom`, `.hornAt`, `.hornSign` | high-frequency horn and the control Horn |
| `.pathLength`, `.pathFrom`, `.pathTo` with `Box::folded` | folded horn |
| `.otherDriver` with `.option` | second driver type and the control Speaker with "Both" |
| `.angledFront` with `.option` | the control Front |
| `.resonance`, `.upper`, `.compliance` | replace that value of the driver |

### Level

Every response has the same loudness for pink noise (step 13). A guitar has more
energy at the bottom, so some cabinets come out up to 6 dB softer than bypass,
and the guide allows 3 dB. `.level` is the default of the Level control: half
a dB steps, at 0 unless the guitar is more than about 2 dB down, and then just enough to
bring it back to 2 dB. Bass cabinets are also measured with a bass (`bass()` in
`Tests/CabTestMeasure.h`) and get a little more or less where that would leave the 3 dB.
Voices, the matching cabinet and the microphones start at 0 dB (`cab.mic-m52` at 1 dB) and
stay within 3 dB for a guitar. A bass through a microphone comes out up to 8 dB louder: that is the proximity
effect at 10 cm.

The tables of the specification belong to Level at 0 dB.

## Adding another kind of block

Derive from `CabBlock`, pass the sources to its constructor and write
`describe()`. Everything else, including "lowcut", "highcut", "mix" and "level" if
the block has them, is done by the base class. `Tests/CabTestEngine.cpp` contains
small working examples of the first two.

- **Stored voices**: one `Source` per voice; the control picks the source and the `Setup`.
  Tone correction and high cut go into `Setup::colour`, a function that returns dB for a
  frequency; `Setup::setting` is its argument. It runs for every bin on the audio thread.
- **Microphones**: `Source::point (height)` instead of a cabinet. Switches of the original
  are a `colour` as well, a switch for the pattern is `Setup::pressure`. A new one is a row
  in `table()` of `SoloMicrophones.cpp`; its curve comes from the table of the family.
- **Matching cabinet**: a `CabinetBlock` with the sources of many cabinets, which calls
  `arrange()` with the one that is wanted. `cabinetIn()` finds a cabinet through its block in
  the registry, so the tables have to be registered first.
- **File player**: has a `Player` and an `Output` but no `Builder`. The control thread reads
  the file, brings it to the sample rate of the host and publishes it; the audio thread
  takes it at the end of a partition, cuts, measures and transforms it in 32 portions and
  fades over. Length, Trim Start, Normalise and Invert go the same way without the file.

`Source/dsp/blocks/IrBlock.cpp` plays files too: two at once, up to ten seconds long. The
player here belongs to the cabinets: short, with their loudness and their controls.

## Decisions the specification leaves open

- Spread works like a balance control: what one side loses, the other one gains.
  Both sides added are the same at every setting.
- Two microphones that cancel each other are lifted by 24 dB at most.
- The reference microphone is flat at every frequency, not only from 20 Hz to
  20 kHz.
- In the folded horn cabinet the walls reflect what leaves the box. The
  specification has no walls there, and the control would have done nothing.
- At 20 Hz and 20 kHz the two cuts are out of the way completely.
- Microphones without a cabinet have the same loudness at every setting, also when they are
  turned away. A figure of eight hears nothing at exactly 90 degrees; the angle stops at
  89.9, up to where its colour stays the same.
- The bass shelf of `cab.mic-m421` is half as deep at 500 Hz as at the bottom. Bass cuts that
  are given with a slope are Butterworth filters.
- `cab.matched` starts with the controls of its first cabinet. When Amp Type changes, the
  microphones stay where they are.
- A response file is only faded out, over the last quarter of Length, when Length really
  cuts something off. Normalise lifts by 60 dB at most.

## Corrections of the specification

`research/specs/cab.json` has the sources.

- The curve of `cab.mic-c84` is not from a graph, because none could be opened. Its note no
  longer says that the response is published.
- The eight-driver cabinets that are two boxes on top of each other (`cab.plain-812`,
  `cab.plain-b810`) or have a chamber for each pair of drivers (`cab.amber-b810`,
  `cab.flag-b810`) were treated as one tall box, with a standing wave they do not have.
  They have walls now (`engine.sections`, step 5), and the voices that use
  `cab.plain-b810` have new answers.
- `cab.work-b115` and `cab.hall-b410` have published sizes and published low ends instead
  of estimated ones. The `cab.flag-*` cabinets that are in the maker's comparison chart
  have its 15 mm panels, and the chart settles which of them are sealed. For
  `cab.flag-b115` it contradicts itself; the note of the block says so.

## Tests

| Program | Checks |
|---|---|
| `CabTestTables` | blocks 0 to 41 against their answers in the specification, measured on their sound |
| `CabTestTheory` | blocks 0 to 41 against the equations written a second time (`CabTestTheory.h`), at random settings; port model, near field, two microphones |
| `CabTestSecondTables` | blocks 42 to 82, as `CabTestTables` |
| `CabTestSecondBoxes` | low ends against the makers' figures; driver, box and port of every bass cabinet found from its sound |
| `CabTestSecondTheory` | blocks 42 to 82 as `CabTestTheory`, with the horn (`CabTestHorn.h`); laws of ports, dividing walls, horns |
| `CabTestSecondMotion` | every dial of blocks 42 to 82 turning at once, low notes, sample rates, reset, memory, time |
| `CabTestThirdCabinets` | blocks 83 to 90: answers, random settings sample by sample, horn, folded horn, clicks |
| `CabTestVoices` | stored voices against their answers and a second calculation; the matching cabinet against the block of every cabinet; clicks |
| `CabTestMicrophones` | microphones without a cabinet: answers, the makers' curves, every position of every switch against a second calculation, room, pair, clicks, sample rates |
| `CabTestFile` | file player: contents, formats, sample rates, controls, bad files, changing files while playing, two threads, memory, time |
| `CabTestCatalogue` | identity and controls of all 124 blocks against the specification; the coverage map |
| `CabTestMotion` | clicks, cross-fade, reset, stereo, cuts, sample rates, memory, time |
| `CabTestEngine` | all 91 cabinets, 25 microphones and 18 voices built from their numbers |

Each program takes less than 25 s. After a change of the specification run
`node scripts/cab-data.js` with `tables`, with `tests` and with `blocks`.

## Limits

- Linear: no compression and no distortion of the driver.
- Nothing was compared with a real cabinet under a microphone.
- A horn is late by a broken number of samples. What that sends ahead of the direct sound
  is cut off, which changes the horn by up to half a dB when the microphone is far away.
- A driver with a Q above 3 in its box still rings a little when the response ends
  after 42.7 ms. The error is up to 1 dB beside its resonance.
- The source in front of a microphone without a cabinet is 10 cm wide. Closer than that the
  lows rise up to 4 dB less than in the makers' curves, which belong to a smaller source.
- A file at another sample rate than the host is off by up to 0.2 dB when its response starts
  with a jump, because the filter in the converter may not begin before the response does.
