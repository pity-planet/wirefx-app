# Contributing

**Sound reports help most.** Open an issue with the form "Sound report": what you heard, the values on the card, what you compared it with, and your interface and buffer.

## Code

How it is built: [the engine](Docs/ENGINE.md).

1. For anything larger than a fix, open an issue first.
2. Build and run the tests as [BUILDING.md](BUILDING.md) says. State what you ran and what you did not.
3. One change per pull request. If a sound changes, say which effect and why. Saved rigs must keep opening, and must sound the same unless that is the point of the change.

Rules of the code:

- The audio thread never allocates, locks, waits or touches a file.
- `Source/dsp` and `Source/engine` do not use JUCE. An effect is a `.cpp` in its family folder, listed in that folder's `register.cpp`.
- A crash must never cost the player's work: write to a temporary file, then rename.
- Everything the player does can be undone. Nothing covers the rig while playing.
- Texts in the app are short, plain English (US).
- An effect says how it was made: circuit model or behavioral model. Never write that it is identical to the hardware.

## What we can take

Only what you wrote yourself or may pass on under the licence of this project. Name the source of a formula, a schematic value or a measurement.

Not accepted: ROM contents, firmware, factory presets of other products, captures or impulse responses you may not share, code from closed or decompiled software, logos, and pictures of real products.

Your contribution comes under the licence of the project. You keep your copyright. Sign off each commit (`git commit -s`) to confirm the [Developer Certificate of Origin](https://developercertificate.org/). The sign-off shows the name and address set in git, so use ones you are happy to show in public. If a tool or an AI wrote a part, say so.

## Before you send

`node tools/release/check.js --everything` finds personal folders, addresses, keys, recordings and files over 5 MB.
