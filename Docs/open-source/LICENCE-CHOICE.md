# The licence: one decision for the owner

The tree already holds the text of the AGPL version 3 in `LICENSE`, and `README_EN.md` says "AGPL-3.0-or-later". Neither has been changed. This page says what fits and what is still to be confirmed.

## What the libraries ask for, as they are used here

- **JUCE 9.0.7** is AGPL-3.0-only or commercial. Used for free, every app or plug-in made from this tree is under the AGPL as a whole.
- **ASIO 2.3** (Windows) is GPL-3.0 or Steinberg's signed agreement. GPL version 3 and AGPL version 3 may be combined; both say so in section 13.
- **Eigen** is MPL-2.0, which may be combined with the AGPL. Its own files stay under the MPL.
- **NAM Core, JSON and the VST3 SDK** are MIT. The parts inside JUCE are MIT, BSD, ISC, Zlib, Apache-2.0 and the like. All fit version 3 of the AGPL. Apache-2.0 would not fit version 2.

## The choice

| | What it means | Good for | Cost |
|---|---|---|---|
| **A. AGPL-3.0-or-later (recommended)** | Everyone may use, change and pass it on, also for money, but has to give the source on the same terms | A free project that stays free. Matches the files that are there | Others cannot put our effects into closed products |
| B. AGPL-3.0-only | The same, fixed to version 3 | Certainty about the text | A later version needs the consent of all contributors |
| C. Own code MIT, finished programs AGPL | Others may use `Source/dsp` and `Source/engine` in closed products | Reach among developers | Someone may sell our sounds and give nothing back. Has to be explained in two places |
| D. Closed or paid, with a JUCE licence | Needs a JUCE licence and a signed ASIO agreement | Selling it alone | Not the free open-source release that was asked for |

**Recommendation: A.** It is what the libraries lead to anyway, and it needs no change to the libraries.

From A you can still move to C later while all code is yours. Once others have contributed, you need their consent.

## To confirm

1. A, B, C or D.
2. The name in the copyright line: `Copyright (C) 2026 <name or project name>`. No source file has such a line yet.
3. Whether each source file gets a short line such as `// SPDX-License-Identifier: AGPL-3.0-or-later`.
4. What happens with the figures of the BD-2W, whose source forbids commercial use while every choice above allows it: [BD-2-SOURCES.md](BD-2-SOURCES.md).

This is a reading of the licence files, not legal advice.
