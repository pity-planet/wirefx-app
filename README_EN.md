# .wirefx 0.1.0 (test15l)

> **Now on the Mac (December 28, 2026).** One `.dmg` installs the app, the VST3 and the AU: [get it from Releases](https://github.com/pity-planet/wirefx-app/releases/latest). Apple silicon, in use in Logic Pro.

Free, open-source multi-effects for guitar, bass, voice and keys. Up to test13 it was called Modular Rig. Windows: app and VST3. Mac: app, VST3 and AU (Logic Pro). For testing, not yet for the stage.

**Windows:** run `wirefx.exe`, or copy `wirefx.vst3` to `C:\Program Files\Common Files\VST3`. Unsigned: Windows may warn, choose "More info", then "Run anyway".
**Mac (Apple silicon, macOS 11 or later):** open the `.dmg` from [Releases](https://github.com/pity-planet/wirefx-app/releases/latest) and double-click `Install wirefx.pkg`: app, VST3 and AU in one go, no password. Unsigned: if macOS will not open it, press "Open Anyway" in System Settings > Privacy & Security. The app is in the Applications folder inside your home folder; allow the microphone, that is how your guitar gets in. Logic Pro: Audio FX > Audio Units > wirefx > .wirefx; if Logic was open, start it again. Short cuts use Cmd instead of Ctrl.
**First sound:** use headphones. The first start asks what you play, where it is plugged in and where you listen, finds the socket with your cable and sets the level. A press on one of four sounds turns the input on and plays it.
**Places:** Rig (make a sound), Play (on stage), Loop, Drums, Record. Settings are behind the gear.
**Presets:** the arrows beside the name change it at once, the name opens the list at the left, beside the rig.
**New in test14:** a new name and icon; presets and settings from before stay in use. Instruments with engines of our own, among them after the DX7, the TB-303, west coast and poly synths, wavetables and samplers. Drives and amps that you put in see about the level of a real guitar; the point where they break up is marked on the gain dial, and overdrives begin there. Delays and reverbs come behind the dry sound. The presets open with ways in by sound, instrument and artist, with favorites and those played last, and a search finds effects as well. Devices with several channels or modes are one block, like the hardware: eighteen Marshalls, Fender, Vox, Mesa/Boogie, Bogner, EVH, Strymon. Presets follow artists song by song; where nothing is published about the gear, they are our own guess. *New* opens Init and twelve boards to begin with, effects can be browsed by maker, and a row can be deleted. The input gain is kept for each interface. The studio records notes, and Play has a set list. Rigs from before sound as they did.

**Effects:** click an empty slot and pick from the list at the left, or drag from it. Search by maker, original model, or the name that other multi-effects use. Select a card and click another effect to replace it, press the dot on a card to switch it on or off, drag a point on the wire to another row to split the signal.
**Devices:** drag a knob, the large scale or the picture. "All settings" opens the rest. Right-click for exact values, macros and MIDI.
**Keys:** the small keyboard beside the list, at the top left, opens a dock on every page: the letters A to P play (Z X octave, C V strength, Shift sustain), arpeggio, sixteen steps, a guitar or bass as keys, MIDI with MPE, two instruments on one keyboard, and all notes off.
**Play along:** open a file on the Record page. "Send through the rig" runs the file through the effects instead of the instrument.

**Known limits:** amplifiers need much CPU: 9 % of a core as a rule and up to 24 % on a Ryzen 7 8745HS, a preset about 10 %; a few with a fuzz into a large amp come close to a whole core for moments. Cabinets are calculated, not recorded. Blocks are circuit models or behavioural models, as marked. On a Mac it was tried as an app and in Logic Pro; Intel Macs have to build it from source and are untested, and the sound was not yet measured against Windows.

.wirefx sends nothing and needs no account: [SECURITY.md](SECURITY.md). How the engine works: [ENGINE.md](Docs/ENGINE.md). Build it: [BUILDING.md](BUILDING.md). Help: [CONTRIBUTING.md](CONTRIBUTING.md). Names: [Docs/open-source/NAMES.md](Docs/open-source/NAMES.md).

Licence: AGPL-3.0-or-later. Product names are trademarks of their owners and serve only to show what a block refers to. There is no affiliation or endorsement. Code, device designs and sounds are our own.
