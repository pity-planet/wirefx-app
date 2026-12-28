# The BD-2 family: figures from a page with a restriction

One page that this project took figures from says that it must not be used commercially. The licence in this tree, the AGPL, lets everybody use the program commercially. This page says what is concerned. **It decides nothing, and it is not legal advice.** The decision is the owner's, before anything is published.

Read on 2026-12-26.

## What the page says

The pages are about the BOSS BD-2 and BD-2W: a private Japanese site with tracings and measurements of the author's own units, `kanengomibako.github.io`, pages `00291` (BD-2), `00293` (BD-2W) and `00299` (a modification).

| Where | What it says |
|---|---|
| Box at the head of 00291 and of 00293 | The information and the schematics are not the maker's but the author's own reverse engineering and may hold mistakes. Then: "また、営利目的（商用）での利用を禁止します。" An English line below it says the same: commercial use is prohibited |
| Page 00299 | No such sentence, only the author's name with a copyright sign |
| Start page of the site | Commercial use of the contents is forbidden **without permission given beforehand**. There is a contact form. Use is at one's own risk |

So the restriction covers information and schematics alike, it does not tell figures from drawings, and the author can lift it.

## What was taken, and where it is

No drawing, photo, plot or sentence of the page is in this tree. These figures are:

| | Figures | Where | From |
|---|---|---|---|
| 1 | All part values and voltages of the BD-2W, Standard and Custom: about 95 parts and two sets of numbers | `Source/dsp/effects/drive/BluesVariants.cpp`, function `addWaza` (block `drive.cypress`) | 00293 |
| 2 | Frequency response of a real BD-2 at Gain 0 and at Gain 100 %, 13 points each, read off a plot; the difference of 34.9 dB between the two at 1 kHz | `Tests/DriveTestBlues.cpp`, `none`, `full` and the check after them | 00291 |
| 3 | Eight harmonics of 500 Hz at 20 % distortion, read off a plot | `Tests/DriveTestBlues.cpp`, `want` | 00291 |
| 4 | Two figures of a simulation: Custom against Standard, +2.4 dB at 700 Hz and -1.6 dB at 5 kHz | `Tests/DriveTestBlues.cpp`, the two checks of Custom | 00293 |
| 5 | How far the Gain pot has turned at 50 %, read off the BD-2W's treble: 17 to 20 % | nowhere. Our own curve is an assumption and has 17 %; the reading only agreed with it | 00293 |
| 6 | Frequency response of a real SD-1W in Standard at Drive 0, Tone 10, 14 points read off a plot | `Tests/RealDriveTest.cpp`, section BOSS SD-1 | 00335 |
| 7 | Frequency response of a real BD-2W in Standard at Gain and Tone 50 %, 8 points, and the bump and the dip of the BD-2 under row 2 | `Tests/RealDriveTest.cpp`, section BOSS BD-2 | 00291 |
| 8 | Curves that the author calculated from his tracings of a TS9 and an SD-1, about 40 points read off two plots | `Tests/RealDriveTest.cpp`, sections TS808 and TS9, BOSS SD-1 | 00336 |

## What was not taken from it

- **The BD-2 itself, `drive.cedar`.** All 71 values in `research/specs/drive.json` name another source, the build document of the Aion FX "Sapphire". Its last page allows commercial use in any quantity and asks for no credit; the few things it forbids are about passing on its boards, such as hiding the circuit under glue. The restricted page was only laid beside it, and the values agreed.
- **The two Keeley blocks, `drive.redwood` and `drive.sequoia`.** They have the values of the BD-2 with the parts that the mod changes, and those come from other pages: the maker's, a builders' document and a forum. The names of the parts in that text (R18, C14, Q10 ...) follow the numbering of the restricted page, most likely that of the BOSS board, and not that of Aion FX. The names do nothing; they could be written anew.

- **The Tube Screamers and the SD-1, `drive.moss`, `drive.tansy` and `drive.maple`.** Their parts come from the documents of Aion FX and General Guitar Gadgets. So do the tracks of the pots: Level straight and Tone S-shaped in the parts lists of General Guitar Gadgets, Drive of the SD-1 straight in the one of Aion FX. The parts list of General Guitar Gadgets also leaves the place of the capacitor across the diodes of the SD-1 empty; the document of Aion FX prints 47 pF there, which we do not follow. The SD-1W, `drive.rowan`, has the same straight Drive and no such capacitor either. The restricted page was laid beside them and says the same. One of these is not independent of it: Aion FX writes that its document follows this author's tracing of the SD-1W, so the straight track of that Drive goes back to him.

## What is a fact that anybody can measure

Every figure in the table describes a thing that can be bought. Somebody with a unit on the desk gets them without the page:

| Figures | How |
|---|---|
| 1, resistors and capacitors | Read the print on the board, measure each part with a meter for resistance and capacitance, one end lifted. Half a day for one unit, and the switch in both positions |
| 1, voltages | A voltmeter at the supply, the reference and the outputs of the three stages |
| 1, types of the transistors and diodes | The print on their cases |
| 2, 3, 6, 7 | A sound card, a sine and a sweep at a known voltage. One hour. This gives better data than reading a plot |
| 8 | Follows from the parts lists of the other two sources; our own netlists give it within 1 dB |
| 4 | Follows from the values in 1; our own netlist gives +2.3 and -1.6 dB without the page's simulation |

Whether figures that describe a device can be tied by such a sentence at all is a question of law and differs from country to country. This page does not answer it.

## What would have to change, if the figures may not stay

| Way | What happens | Cost |
|---|---|---|
| Ask the author | The site offers it. A yes in writing would be kept beside this page | a letter |
| Measure a unit | Rows 1 to 4 are replaced by our own readings. The block may sound a little different, by the tolerance of the parts | a BD-2W and a BD-2, a day |
| Keep the block without the values | `drive.cypress` gets the BD-2's values and a tone fitted by ear or to our own recording, and is called behavioural. Its id has to stay, saved rigs use it | half a day |
| Take the block out | Old rigs that hold it lose the effect. Rows 2 and 3 of the test have to go as well, or be measured | an hour |

The tests in rows 2 to 4 and 6 to 8 are not part of the program people get. They are part of the source tree.

## Until then

`drive.cypress` says in its own description that it is solved from a published tracing. `THIRD_PARTY.md` and `Docs/open-source/RELEASE.md` point here.
