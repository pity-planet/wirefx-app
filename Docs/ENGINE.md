# The engine of .wirefx

[한국어](엔진_설명.md) · [Main page](../README_EN.md)

Every sound of .wirefx is worked out while you play, by the code in this repository: 1013 effects, the drums, the looper and the master. There are no recorded samples in it and no code of other products. The only recordings are the files that you load yourself (`.nam`, impulse responses, recordings for the instruments).

## At a glance

```
guitar, microphone
   │
input stage      gain and low cut for each instrument
   │
rig              6 rows of up to 24 places; rows split and join
   │             one block = one effect = an engine of its own
looper           can stand in front of the rig as well
drums
   │
master           preamp → equalizer → compressor → limiter
   │
output
```

| Layer | Folder | What it does |
|---|---|---|
| Effects | `Source/dsp` | The mathematics of the sound. Knows nothing of windows or plug-ins |
| Engine | `Source/engine` | Wires the effects, changes presets and scenes, runs looper and drums |
| Interface and plug-in | `Source/plugin` | Window, files, audio device, DAW. The only layer that uses JUCE |

The two lower layers are plain C++20. They can be tested without a window and moved to other hardware.

## Every device has an engine of its own

This is the first rule of the project. No engine gets other numbers and another name. Elementary parts are shared (filters, delay lines, circuit solvers), but the path of the signal is drawn anew for each device. One with several channels or modes is one block with all of them, like the hardware.

Each effect says how it was made:

| Method | Meaning | Number |
|---|---|---|
| **Circuit model** | voltages and currents are computed from the part values of published schematics | 274 |
| **Behavioral model** | the inside is not published: designed after known controls, ranges and measurements | 716 |
| Utility | mixers, gates, meters: nothing is being modeled | the rest |

Neither means identical to the original. All of them: [Effect list](Effect_List.md).

### How a circuit model makes its sound

1. The digital signal becomes **volts**; full scale is 4.36 V. The real level of a guitar meets the real circuit, so soft playing stays clean and hard playing breaks up.
2. The rate goes up as far as needed (**oversampling**); amplifiers run at 192 kHz. This keeps the high harmonics of distortion from folding back into what can be heard.
3. The circuit is a **list of parts** written as text. Its linear side, resistors and capacitors, is reduced to small matrices, and only when a dial moves.
4. What bends, that is diodes, transistors and tubes, is solved for every sample with **Newton's method**, until the answer no longer moves.
5. The rate comes down again.

A dial turns a potentiometer inside the circuit and does not just scale a number. That a tone control also changes the gain a little, as on the hardware, comes by itself.

## Family by family

**Amplifiers.** One circuit from the input jack to the loudspeaker. It is cut at the grids of the tubes, predicted once from back to front and corrected once from front to back. The power supply is computed too, so its voltage gives way when you play hard (Sag). More: [amp-engine.md](amp-engine.md)

**Cabinets and microphones.** Not recorded. The response is calculated from the driver, the box, and the type and place of the microphone. When a microphone moves, the new response is worked out in small portions and faded in. More: [cab-engine.md](cab-engine.md)

**Drive and fuzz.** Lists of parts with the curves of diodes, transistors, JFETs and op-amps. A fuzz also has the pickup of the guitar in front of it as part of the circuit. More: [drive-engine.md](drive-engine.md)

**Delay.** The medium differs from engine to engine: a bucket brigade is a row of cells with a clock of its own, tape has a motor, heads and flutter, a digital one is a clean line. So turning the time bends the pitch in a different way on each. More: [delay-engine.md](delay-engine.md)

**Reverb.** Networks of delay lines and all-passes that feed each other. Spring, plate, hall and shimmer each have a network of their own.

**Modulation.** Chorus, flanger, phaser, tremolo, vibe. The shape of the oscillator, the time a lamp takes to glow and cool, and the slow answer of a photocell are part of the sound. More: [modulation-engine.md](modulation-engine.md)

**Filter, EQ, wah.** Coil wahs and ladder filters are circuits, precise equalizers are filters that follow their analog curves. More: [filter-engine.md](filter-engine.md)

**Compressors.** Optical, FET, tube and OTA each have a control loop of their own, and attack and release come out of that loop.

**Pitch and voice.** The pitch is found, the periods of the wave are marked, and they are set down again at a new distance. In chords up to eight notes are told apart. For a voice, the vocal cords and the resonance of the mouth are handled separately.

**Synths and instruments.** FM, acid bass, west coast, poly, wavetable, sampler. Played from keys, MIDI (with MPE), or a guitar or bass.

**File players.** `.nam` files run on the open-source [NeuralAmpModelerCore](../THIRD_PARTY.md); impulse responses go through a convolution without added delay.

**Drums.** Not sampled: the ringing is calculated from the size, material and tuning of drums and cymbals.

## How the rig works

- **The signal only runs from left to right.** No layout can feed back into itself.
- **Delays are matched:** where rows of different latency meet, the earlier one waits, so nothing is out of phase.
- **Dials** travel to their new value in small steps and do not click.
- **Scenes:** when much changes, a second copy of the effect starts beside the old one with the new values, and the sound goes over once it has settled.
- **Tails:** a delay or reverb that is switched off rings out.
- **Blocks at rest:** an effect that is off costs no CPU once its tail is gone.
- **Accidents:** a block that puts out invalid numbers or something absurdly loud is muted by itself and started again.
- **Limiter:** keeps the output below full scale. It does not look ahead, so it adds no latency, and below the ceiling it changes nothing.
- **Compatibility:** saved rigs open in later versions. Where dials were reordered, old values are carried over.

## Without dropouts

The audio thread never allocates memory, locks, waits or reads a file. When you edit the rig, another thread builds the new wiring completely and swaps it in at once.

Rows that do not depend on each other are shared among several cores. If a helper is late, the audio thread does not wait for it and does the work itself. Heavy computations handle several numbers at once (AVX2 on Intel and AMD, NEON on Apple silicon), and plain C++ does the same where neither fits.

## How it is checked

The programs in `Tests` use no real audio device and no window.

- Circuits are compared with a second solver that was written separately.
- Frequency response, harmonics, loudness and times are compared with set numbers.
- Dials go to their ends and odd signals go in, to see that nothing runs away.
- Saved rigs have to open and sound as before.

How to run them: [BUILDING.md](../BUILDING.md).

## New to the code?

1. `Source/dsp/core/Effect.h`: the contract of every effect. It is short.
2. `Source/dsp/effects/drive/MossDrive.cpp`: an example of a circuit model.
3. `Source/dsp/effects/modulation/CompactChorus.cpp`: the shortest complete example of a modulation effect.
4. `Source/engine/Engine.h`: the structure of the rig and the rules of its signal.
5. [EFFECT_GUIDE.md](EFFECT_GUIDE.md): how to make a new effect.

To take part, see [CONTRIBUTING.md](../CONTRIBUTING.md); for names and trademarks, [NAMES.md](open-source/NAMES.md). Licence: AGPL-3.0-or-later.

© 2026 yhk.
