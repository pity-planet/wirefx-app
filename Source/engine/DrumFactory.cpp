// The factory patterns, all written for this project, in a short notation.
//
//   fill|intro|ending  name meter grid [bars]
//   beat  id|name|genre|kit|meter|bpm|swing|grid|four fills|intro|ending
//   A, B, C, D         B, C and D start as a copy of A; "D:C" copies C instead
//   K x...|....        one track, see drumStepsFromText(); "K -" takes it out
//
// K kick, S snare, I cross-stick, C clap, H O P closed, open and pedal hat,
// 1 2 3 toms, Z crash, R ride, B bell, T shaker, U L hand drums.
// A line has to fill its section evenly. "K! ..." is meant to drift against it.
// In fills, intros and endings a short line is padded with rests; "+" repeats it.

#include "DrumPattern.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>

namespace mr
{
namespace
{
constexpr const char* kFills = R"(
fill tumble 4/4 4
K x...+
S xxxx
1 ....|xxxx
2 ....|....|xxxx
3 ....|....|....|xxXX
fill snarewalk 4/4 4
K x...|....|x...|..x.
S xggx|ggxg|xgxg|XxXx
P ....|m...|....|m...
fill offcentre 4/4 4
H x.x.|x.x.
K x...|..x.|.x..|x.x.
S ....|X...|X..X
1 ....|....|....|.X..
3 ....|....|..x.|...X
fill threes 4/4 4
S X..X|..X.|.X..|X..X
3 .xx.|xx.x|x.xx|.xx.
K x...|....|x...|....
fill flurry 4/4 4
K x...+
S x*2.x.|x...|..x*2.|X.X.
1 ....|..x.|....|.x..
3 ....|....|x...|...x
fill halfgroove 4/4 4
H m.m.|m.m.
K x...|..x.|x...|....
S ....|X...|x.xx|XxXX
fill stopgap 4/4 4
Z X...
K X...|....|....|x.x.
S ....|..x.|x.x.|XXXX
fill doubles 4/4 4
K x...|x...|x...|x...
S x*2..x*2|..x*2.|x*2.x*2.|x*2x*2X*2X*2
fill ghostroll 4/4 4
S gXgg|Xggx|gXgX|gXXX
K x...|..x.|....|x...
H x...|x...|x...|x...
fill downstairs 4/4 4
K x...|....|x...|....
1 x.xx|....|x...|....
2 ....|x.xx|..x.|x...
3 ....|....|...x|.xXX
fill linear 4/4 4
K x..x|..x.|.x..|x..x
S .x..|x..x|..x.|.x..
1 ..x.|.x..|x...|..x.
3 ....|....|...x|....
fill lightstick 4/4 4
I x...|..x.|..x.|x...
S ....|....|....|gsmx
K x...|....|x...|....
H s.s.|s.s.|s.s.
fill hatbreak 4/4 4
H xmxm|xmx.|xmxm|x...
O ....|...x|....|..X.
S ....|X..g|.g..|X..X
K x..x|....|x.x.|.x..
fill timbales 4/4 4
B x...|x...|x...|x...
1 ..x.|xx.x|....|x*2...
2 ....|....|x.xx|..X.
K x...|....|x...|....
fill palms 4/4 4
T m.m.+
U x.xx|..xx|x.xx|x*2xXX
L .x..|xx..|.x..|....
fill rollup 4/4 4
K x...|x...
S m...|m...|m.m.|xxXX
C ....|....|....|x*2x*2X*4X*4
fill stutter 4/4 4
H x.x.|x.x.|x.x.
K x...|x...|x*2.x*2.|x*4...
S ....|X...|....|..X*3.
fill clapbuild 4/4 4
O ..x.|..x.|..x.
K x...|x...|x...|....
C x...|x...|x.x.|xxxx
fill dropout 4/4 4
H x.x.|x.x.|x.x.|x*3.x*2.
K x..x
S ....|X...|....|X..X
fill thunder 4/4 4
K xxxx+
S x...|x...|x.x.|xxxx
1 ..x.
2 ....|..x.
3 ....|....|.x.x
fill blastout 4/4 4
K x.x.+
S xxxx|xxxx|XxXx|XXXX
fill dubrim 4/4 4
I x..x|..x.|x..x*3
S ....|....|....|X...
K ....|....|x...|....
fill trainyard 4/4 4
K x...+
S xgxg|xxgx|gxxg|xxXX
fill heavydrop 4/4 4
Z X...|....|X...|....
K X...|...x|X...|....
S ....|....|....|X.XX
3 ....|xx..|..xx|....

fill triproll 4/4 3
K x..+
S x.x|x.x|xxx|XXX
fill triptoms 4/4 3
K x..+
1 xxx
2 ...|xxx
3 ...|...|xxx|..X
S ...|...|...|xX.
fill trade 4/4 3
R x..|x.x|x..
P ...|m..|...|m..
S s.m|..m|.m.|m.x
K ..x|...|x..|..x
fill setup 4/4 3
R x..|x.x
P ...|m..|...|m..
1 ..x|x..
2 ...|..x|x..
S ...|...|..x|.x.
K x..|...|..x|x.X
fill turnback 4/4 3
R x.x|x.x|x..
K x..|..x|x..|...
S ...|X..|x.x|xxX
fill broom 4/4 3
S m.s|m.s|msm|x.X
P ...|m..|...|m..
K s..|s..|s..|x..

fill slowrun 12/8 2
H xmm|xmm
K x..|..x|x..|...
S ...|X..|xxx|XXX
fill slowtoms 12/8 2
H xmm|x..
K x..|...|x..|x..
S ...|X..
1 ...|...|xxx
3 ...|...|...|xxX
fill bellfill 12/8 2
B x.x|.xx|.x.|x.x
U x.x|.xx|x.x|xxx
L .x.|x..|.x.
K x..|x..|x..|x..

fill waltzroll 3/4 4
K x...|....|....
S ....|x.xx|XxXX
H x.x.
fill waltztoms 3/4 4
K x...|x...|x...
1 x.xx
2 ....|x.xx
3 ....|....|xxXX
fill waltzswing 3/4 3
R x..|x.x
P ...|m..|m..
S ..m|..m|xmX
K x..|...|..x

fill sixroll 6/8 4
K x.....|x.....
S x.xxxx|x.XXXX
fill sixtoms 6/8 4
K x.....|x.....
1 x.xx
2 ....xx
3 ......|x.x.xX

fill fiveroll 5/4 4
K x...|....|....|x...|....
H x.x.|x.x.|x.x.
S ....|X...|....|x.xx|XXXX
fill fivetoms 5/4 4
K x...+
S xxxx
1 ....|xxxx
2 ....|....|xxxx
3 ....|....|....|xxxx|x.X.
fill fiveswing 5/4 3
R x..|x.x|x..
P ...|m..|...|m..
S ..m|...|..m|xmx|.xX
K x..|...|...|...|x..

fill sevenroll 7/8 4
K x...|....|x.....
S x.x.|xxxx|XxXXXX
fill seventoms 7/8 4
K x...|x...|x.....
1 xxxx
2 ....|xxxx
3 ....|....|x.xxxX
fill sevenlong 7/4 4
K x...|....|x...|....|x...|....|....
H x.x.|x.x.|x.x.|x.x.
S ....|X...|....|X...|x.xx|xxxx|XXXX
fill nineroll 9/8 4
K x...|x...|x...|x.....
S x.x.|x.x.|xxxx|XxXXXX
fill elevenroll 11/8 4
K x.....|x.....|x.....|x...
S x.....|x.xx..|x.xxxx|XXXX
fill fiveeight 5/8 4
K x.....|x...
S x.xxxx|XXXX
fill thirteenroll 13/8 4
K x.....|x.....|x.....|x...|x...
S x.....|X.....|x.xxxx|xxxx|XXXX
fill fifteenroll 15/8 4
K x...|x...|x...|x...|x...|x...|x.....
S ....|X...|....|X...|x.x.|xxxx|XxXXXX
fill sixwide 6/4 4
K x...|....|x...|....|x...|....
S ....|X...|....|x.xx|xxxx|XXXX

intro sticks 4/4 4 1
I x...|x...|x...|x...
S ....|....|....|..gx
intro hatlead 4/4 4 1
H x.m.|x.m.|x.m.|x...
O ....|....|....|..x.
K ....|....|....|x...
intro floor 4/4 4 2
K x...+
C ....|....|....|....|....|....|....|x.xx
H ....|....|....|....|..x.|..x.|..x.|..x.
intro palmlead 4/4 4 1
T m.sm+
U ....|....|..x.|xxXX
intro sticksw 4/4 3 1
I x..|x..|x..|x..
S ...|...|...|.gx
intro ridelead 4/4 3 1
R x..|x.x|x..|x.x
P ...|m..|...|m..
K ...|...|...|..x
intro slowsticks 12/8 2 1
I x..|x..|x..|x..
S ...|...|...|.gx
intro belllead 12/8 2 1
B x.x|.xx|.x.|x.x
intro three 3/4 4 1
I x...|x...|x...
S ....|....|..gx
intro threesw 3/4 3 1
R x..|x.x|x.x
P ...|m..|m..
intro six 6/8 4 1
I x.x.x.|x.x.x.
S ......|....gx
intro five 5/4 4 1
I x...|x...|x...|x...|x...
S ....|....|....|....|..gx
intro fivesw 5/4 3 1
R x..|x.x|x..|x..|x.x
P ...|m..|...|m..
intro seven 7/8 4 1
I x...|x...|x.x.x.
S ....|....|....gx
intro sevenl 7/4 4 1
I x...|x...|x...|x...|x...|x...|x...
S ....|....|....|....|....|....|..gx
intro nine 9/8 4 1
I x...|x...|x...|x.x.x.
intro eleven 11/8 4 1
I x.....|x.....|x.....|x.x.
intro fivee 5/8 4 1
I x.....|x.x.
intro thirteen 13/8 4 1
I x.....|x.....|x.....|x...|x.x.
intro fifteen 15/8 4 1
I x...|x...|x...|x...|x...|x...|x.x.x.
intro sixw 6/4 4 1
I x...|x...|x...|x...|x...|x...
S ....|....|....|....|....|..gx

ending crashout 4/4 4 2
K x...|..x.|x...|x.x.|X...
S ....|X...|x.xx|XXXX
H x.x.|x.x.
Z ....|....|....|....|X...
ending button 4/4 4 1
K x...|..x.|..X.
S ....|X...|x.X.
H x.x.|x.x.
Z ....|....|..X.
ending toms 4/4 4 2
K x...|x...|x...|x...|X...
1 xxxx
2 ....|xxxx
3 ....|....|xxxx|xxxx
Z ....|....|....|....|X...
ending fade 4/4 4 2
K x...|....|x...|....|m...
I ....|x...|....|..x.|x...
R ....|....|....|....|m...
ending palmend 4/4 4 2
T m.sm|m.sm|m.sm|m...
U x.xx|..xx|x.xx|x.x.|X...
L ....|x...|....|.x.x|X...
ending machine 4/4 4 2
K x...|x...|x...|x...|X...
C ....|x...|....|x*2.x*4.
O ..x.|..x.|..x.|....
Z ....|....|....|....|x...
ending shufflend 4/4 3 2
K x..|..x|x..|x.x|X..
S ...|X..|x.x|xxx
R x.x|x.x
Z ...|...|...|...|X..
ending tag 4/4 3 2
R x..|x.x|x..|x.x|x..
P ...|m..|...|m..
S ...|..m|.m.|..X
K ...|...|..x|...|x..
ending slowend 12/8 2 2
H xmm|xmm|xmm
K x..|..x|x..|x.x|X..
S ...|X..|...|xxX
Z ...|...|...|...|X..
ending bellend 12/8 2 2
B x.x|.xx|.x.|x.x|x..
U x.x|.x.|xx.|xxx|X..
K x..|x..|x..|x..|x..
ending threeend 3/4 4 2
K x...|....|....|X...
S ....|x.x.|xxXX
Z ....|....|....|X...
ending threeswe 3/4 3 2
R x..|x.x|x.x|x..
P ...|m..|m..
S ...|..m|..x
K ...|...|..x|x..
ending sixend 6/8 4 2
K x.....|x.....|X.....
S x.x.x.|x.xxXX
Z ......|......|X.....
ending fiveend 5/4 4 2
K x...|....|....|x...|....|X...
S ....|X...|....|x.xx|XXXX
Z ....|....|....|....|....|X...
ending fiveswe 5/4 3 2
R x..|x.x|x..|x..|x.x|x..
P ...|m..|...|m..
S ...|..m|...|..m|..X
K ...|...|...|...|...|x..
ending sevenend 7/8 4 2
K x...|x...|x.x...|X...
S x.x.|x.x.|xxXXXX
Z ....|....|......|X...
ending sevenlend 7/4 4 2
K x...|....|x...|....|x...|....|....|X...
S ....|X...|....|X...|....|x.xx|XXXX
Z ....|....|....|....|....|....|....|X...
ending nineend 9/8 4 2
K x...|x...|x...|x.....|X...
S ....|x.x.|....|x.xxXX
Z ....|....|....|......|X...
ending elevenend 11/8 4 2
K x.....|x.....|x.....|x...|X...
S ......|x.....|x.x.x.|XXXX
Z ......|......|......|....|X...
ending fiveeend 5/8 4 2
K x.....|x...|X...
S x.x.x.|XXXX
Z ......|....|X...
ending thirteenend 13/8 4 2
K x.....|x.....|x.....|x...|x...|X...
S ......|x.....|......|x.x.|XXXX
Z ......|......|......|....|....|X...
ending fifteenend 15/8 4 2
K x...|x...|x...|x...|x...|x...|x.....|X...
S ....|x...|....|x...|....|x.x.|xxXXXX
Z ....|....|....|....|....|....|......|X...
ending sixwend 6/4 4 2
K x...|....|x...|....|x...|....|X...
S ....|X...|....|X...|x.xx|XXXX
Z ....|....|....|....|....|....|X...
)";

constexpr const char* kRock = R"(
beat rock-eighth|Eighth Street|Rock|timber|4/4|118|50/16|4|tumble,halfgroove,offcentre,downstairs|sticks|crashout
A
K x...|....|x.x.|....
S ....|X...|....|X...
H x.m.
B
K x..x|....|x.x.|..x.
H x.m.|x.m.|x.m.|x...
O ....|....|....|..x.
C
H -
R x.m.
K x...|..x.|x.x.|....
P ....|m...
D:C
R -
P -
O x.m.
K x.x.|..x.|x.x.|..x.
Z x...|....|....|....|....|....|....|....
beat rock-wall|Four to the Wall|Rock|stone|4/4|126|50/16|4|threes,tumble,stopgap,heavydrop|sticks|crashout
A
K x...
S ....|X...
H x.x.
B
S ....|X...|....|X..x
T x.m.
C
H -
R x.x.
K x...|x...|x...|x.x.
D
H -
O x.x.
S ....|X..x|....|X.xx
Z x...|....|....|....|....|....|....|....
beat rock-halfmoon|Half Moon|Rock|stone|4/4|76|50/16|4|heavydrop,downstairs,tumble,threes|sticks|toms
A
K x...|..x.|..x.|....
S ....|....|X...|....
H x.m.
B
K x...|..xx|..x.|..x.
S ....|....|X...|..g.
H xmmm
C
H -
R x...|x.m.
K x..x|..x.|..x.|x...
D
H -
3 x.m.|x.m.|x.m.|x.mm
K x...|..x.|..x.|.x..
S ....|....|X...|...g
Z x...|....|....|....|....|....|....|....
beat rock-frontrow|Front Row|Rock|stone|4/4|184|50/16|2|snarewalk,stopgap,tumble,blastout|sticks|crashout
A
K x...|x.x.
S ..X.
H x
B
K x..x|.x..
C
H -
R x
K x.
S .X
D
H -
O x.
K x..x|x.x.
Z x...|....|....|....
beat rock-gravel|Gravel Shuffle|Rock|timber|4/4|124|50/16|3|triproll,triptoms,turnback,triproll|sticksw|shufflend
A
K x..|..x|x..|...
S ...|X..
H x.x
B
K x.x|..x|x.x|..x
S ...|X..|..g|X..
C
H -
R x.x
P ...|m..
K x..|..x|..x|..x
D
H -
3 x.x|x.x|x.x|x.x
K x..|x..
S ...|X..|...|X.x
beat rock-engine|Floor Tom Engine|Rock|stone|4/4|142|50/16|4|downstairs,tumble,threes,flurry|sticks|toms
A
3 x.m.
S ....|X...
K x...|....|x...|..x.
B
3 x.mm
T x...
C
3 -
H x.x.
K x..x|..x.|..x.|.x..
D
3 x.x.|x.x.|x.x.|x.xx
2 ....|..x.
K x...|x...
Z x...|....|....|....|....|....|....|....
beat rock-curb|Neon Curb|Rock|pocket|4/4|132|50/16|4|clapbuild,halfgroove,hatbreak,stopgap|hatlead|button
A
K x...
S ....|X...
H xm.m
O ..x.
B
K x...|x..x|x...|x...
C ....|x...
C
O -
H xmxm
B x...|x...|x.x.|x...
D:B
S ....|X..g|.g..|X..x
T xmxm
beat rock-field|Big Field|Rock|stone|4/4|92|50/16|4|downstairs,heavydrop,tumble,threes|floor|toms
A
K x..x|....|x...|....
S ....|X...|....|X...
3 x..x|..x.|x...|x...
2 ....|..x.|....|..x.
B
H x...
S ....|X...|...g|X...
C
3 -
2 -
R x.x.
K x..x|..x.|x..x|....
D:C
R -
O x...
K x.xx|..x.|x..x|..x.
Z x...|....|....|....|....|....|....|....

beat pop-lantern|Slow Lantern|Pop|timber|4/4|68|50/16|4|lightstick,halfgroove,downstairs,tumble|hatlead|fade
A
K x...|....|x.x.|....
I ....|x...
H m.s.
B
I -
S ....|X...
H msms
K x...|...x|x.x.|....
C:B
H -
R x.s.
P ....|m...
D:B
K x..x|...x|x.x.|..x.
S ....|X..g|.g..|X...
H x.s.
Z x...|....|....|....|....|....|....|....
beat pop-weather|Radio Weather|Pop|timber|4/4|100|50/16|4|halfgroove,clapbuild,offcentre,tumble|sticks|button
A
K x..x|..x.|..x.|....
S ....|X...
H x.m.
B
T xmsm
K x..x|..x.|..xx|..x.
C
H -
R x.m.
C ....|x...
D:C
R -
O x...|x.m.
K x..x|..x.|x.x.|..x.
Z x...|....|....|....|....|....|....|....
beat pop-parade|Tambourine Parade|Pop|pocket|4/4|122|50/16|4|snarewalk,tumble,halfgroove,threes|sticks|crashout
A
K x...|..x.|x...|..x.
S x...|x...
T x.X.
H x.x.
B
K x.x.|..x.|x.x.|..x.
S x...|x...|x...|x..x
C
S ....|X...
C ....|x...
R x.x.
H -
D
S x...|x...|x.x.|x.xx
O ..x.
H -
beat country-train|Freight Yard|Country|wire|4/4|108|50/16|4|trainyard,snarewalk,trainyard,ghostroll|sticks|button
A
K x...|....|x...|....
S gsXs|gsXs
P ....|m...
B
K x...|..x.|x...|..x.
S gsXg|gsXs|gsXg|XsXs
C
S ggXg
I ....|x...
D
K x...
S gsXs|gsXs|gsXs|XXsX
R x.x.
beat country-porch|Two Step Porch|Country|timber|4/4|176|50/16|2|snarewalk,halfgroove,tumble,trainyard|sticks|button
A
K x...|x...
S ..x.
H x.x.
B
K x...|x..x
H xmxm
C
S -
I ..x.
R x.xm
H -
D
S ..X.|..Xx
H -
R xmxm
P ..m.
)";

constexpr const char* kBlues = R"(
beat blues-porch|Back Porch Shuffle|Blues|timber|4/4|112|50/16|3|triproll,turnback,triptoms,turnback|sticksw|shufflend
A
K x..|x..
S ...|X..
H x.x
B
K x..|x.x|x..|x.x
S ..g|X.g
C
H -
R x.x
P ...|m..
S ..g|X.g|..g|X.g
D:C
R -
O x..|x.x
K x.x|x.x
Z x..|...|...|...|...|...|...|...
beat blues-twelve|Slow Twelve|Blues|timber|12/8|90|50/16|2|slowrun,slowtoms,slowrun,slowtoms|slowsticks|slowend
A
K x..|..x|x..|...
S ...|X..
H xmm
B
K x..|..x|x.x|..x
S ...|X.g|...|X..
C
H -
R xmm
P ...|m..
D:C
K x.x|..x|x.x|..x
S ..g|X.g|..g|X.g
Z x..|...|...|...|...|...|...|...
beat blues-flattire|Flat Tyre|Blues|pocket|4/4|132|50/16|3|turnback,triproll,triptoms,turnback|ridelead|shufflend
A
K x..|x..
S g.g|X.g
H x..|x..
B
K x..|x.x
H x.x
C
H -
R x.x
P ...|m..
K x.x|x..|x.x|x..
D
S g.g|X.g|g.g|X.x
B x..
beat blues-delta|River Road|Blues|dust|4/4|96|58/16|4|snarewalk,halfgroove,lightstick,downstairs|sticks|button
A
K x...|x...
S ....|X...|...g|X...
H x.m.
B
K x..x|x...|x..x|x.x.
C
H -
T x.xm
I ....|x...
S -
D:B
O ..x.
H x...
S .g..|X..g|.g..|X.g.
beat blues-harbour|Harbour Rhumba|Blues|timber|4/4|116|50/16|4|timbales,downstairs,palms,timbales|hatlead|toms
A
K x...|..x.|x...|..x.
I ..x.|....|x...|x...
3 ....|..x.|....|..xx
R x.m.
B
2 ....|x...|....|x...
B x...
C
I -
S x..x|..x.|..x.|x...
D:C
K x..x|..x.|x..x|..x.
U ..x.|..xx
beat blues-minor|Minor Avenue|Blues|wire|4/4|84|50/16|3|broom,trade,broom,turnback|ridelead|tag
A
K x..|..x|x..|...
I ...|x..
H m.s|m.s
B
I -
S ..g|x..|..g|x.g
C
H -
I -
R x..|x.x
P ...|m..
S ...|x..|.g.|x..
D:C
K x..|..x|..x|..x
S .gg|x.g|.gg|x.g
)";

constexpr const char* kFunk = R"(
beat funk-elbow|Elbow Grease|Funk|pocket|4/4|98|52/16|4|hatbreak,linear,ghostroll,flurry|sticks|button
A
K x..x|....|..x.|..x.
S ..g.|X..g|.g..|X..g
H x.x.
B
K x..x|..x.|..xx|....
H xmxm
C
H xmx.|xmxm|xmx.|xmxm
O ...x|....|...x|....
S .g..|X.g.|g...|X...
D
H -
R x.xm
K xx..|..x.|.xx.|..x.
S ..g.|X.gg|.g.g|X..X
beat funk-sticky|Sticky Sixteen|Funk|pocket|4/4|106|50/16|4|ghostroll,hatbreak,linear,snarewalk|hatlead|button
A
K x.x.|..x.|.x..|..x.
S ....|X..g|..g.|X.g.
H xmxm
B
K x.x.|..xx|.x..|..x.
O ....|....|..x.|....
H xmxm|xmxm|xm.m|xmxm
C
H x.x.
B x..x|..x.|x.x.|..x.
D
S ..gg|X.gg|g.gg|X.gX
K x..x|..x.|.xx.|x...
beat funk-linear|One at a Time|Funk|pocket|4/4|100|54/16|4|linear,flurry,hatbreak,ghostroll|sticks|button
A
K x...|..x.|.x..|..x.
H .xx.|xx..|x.x.|xx..
S ...g|...X|...g|...X
B
K x..x|..x.|.x..|..x.
H .x..|xx..|x.x.|xx..
S ..g.|...X|...g|...X
C
K x...|.x..|x..x|....
S ..X.|..g.|..X.|..Xg
H .x.x|x..x|.x..|xx..
D
K x...|..x.|.x..|x..x
S ...X|...g|...X|..X.
R .xx.|xx..|x.x.|.x..
H -
beat funk-parish|Parish Parade|Funk|timber|4/4|96|58/16|4|snarewalk,downstairs,ghostroll,flurry|sticks|button
A
K x..x|..x.|..x.|x...
S xggx|ggxg|gxgg|xgxg
P ....|m...
B
S xggx|ggxg|ggxg|xx.x
B x..x|..x.|..x.|x...
C
S X.gx|.gx.|gXgg|x.xx
K x..x|..x.|..x.|x.x.
D
T x.xm
K x..x|..x.|x.x.|x.x.
S XggX|ggXg|gXgg|XgXX
beat funk-halfstep|Half Step Strut|Funk|pocket|4/4|88|56/16|4|flurry,hatbreak,linear,stopgap|sticks|button
A
K x..x|....|...x|..x.
S .g.g|.g.g|X.g.|g..g
H x.x.
B
K x..x|..x.|...x|..x.
O ....|....|....|..x.
H x.x.|x.x.|x.x.|x...
C
H xmxm
K xx..|..x.|...x|.xx.
D
H -
R x...|x.x.
C ....|....|x...|....
K x..x|..x.|.x.x|..x.
beat funk-cousin|Disco Cousin|Funk|pocket|4/4|118|50/16|4|clapbuild,hatbreak,halfgroove,rollup|floor|machine
A
K x...|x...|x..x|x...
S ....|X...|....|X..g
H x..m
O ..x.
T ..xm
B
C ....|x...
K x...|x...|x...|x..x
C
T xmxm
B ..x.|..x.|..x.|..xx
D
O -
H xmxm
K x..x|..x.|x..x|..x.
S ....|X...|....|X..x
beat funk-rocket|Pocket Rocket|Funk|pocket|4/4|112|50/16|4|hatbreak,flurry,ghostroll,linear|hatlead|button
A
K x...|...x|..x.|....
S ....|X...|.g..|X...
H x.x.
B x...
B
K x..x|...x|..x.|.x..
B x.x.|x..x|x.x.|x...
C
B -
H xmx.|xmxm|x.xm|xmx.
O ...x|....|.x..|...x
D
S ....|X.g.|.g.g|X..g
U ..x.|.xx.|..x.|x.xx
L x...|....|x..x|....
beat soul-engine|Motor Row|Soul|pocket|4/4|116|50/16|4|snarewalk,tumble,halfgroove,threes|sticks|button
A
K x...|..x.|x.x.|....
S x...|x...
H x.x.
B
T xmXm
K x..x|..x.|x.x.|..x.
C
S ....|X...
H -
R x.x.
K x..x|....|x.x.|....
D:B
S x...|x...|x...|x.xx
O ..x.
H x...
)";

constexpr const char* kMetal = R"(
beat metal-barrel|Double Barrel|Metal|anvil|4/4|160|50/16|4|thunder,tumble,blastout,heavydrop|sticks|crashout
A
K x
S ....|X...
R x...
B
R x.x.
S ....|X...|....|X..X
C
R -
O x...
K xxxx|x.x.
D
R -
Z x...
K x
S ....|....|X...|....
beat metal-gallop|Gallop Line|Metal|anvil|4/4|172|50/16|4|thunder,downstairs,snarewalk,blastout|sticks|crashout
A
K x.xx
S ....|X...
H x...
B
H -
R x.x.
C
K x.xx|x.xx|x.x.|x.xx
O x...
H -
D
K x.xx
S ....|....|X...|....
Z x...|....|x...|....
H -
beat metal-furnace|Blast Furnace|Metal|anvil|4/4|200|50/16|4|blastout,thunder,tumble,blastout|sticks|crashout
A
K x.
S .X
R x.
B
K x
S x.
R x.
C
K x
S ....|X...
R -
O x...
D
K x.x.
S x.x.
R -
Z x...|....|....|....
O x.x.
beat metal-lowgate|Low Gate|Metal|anvil|4/4|132|50/16|4|heavydrop,stopgap,thunder,downstairs|sticks|button
A
K x..x|..x.|x...|x.x.
S ....|....|X...|....
O x...
B
K x..x|..x.|x..x|..xx
C
O -
R x...|x...
K xx.x|..xx|.x..|x.x.
D
O -
Z x...|....|x...|....
K x...|.xx.|....|.xxx
beat metal-commute|Thrash Commute|Metal|anvil|4/4|190|50/16|2|snarewalk,blastout,thunder,tumble|sticks|crashout
A
K x.x.
S .X.X
H x.x.
B
K xxx.|xxx.
S ..X.
H -
R x
C
K x..x|.xx.
S ..X.
D
H -
Z x...|....
K x.x.|x.xx
S .X.X|.X.X
beat metal-tide|Doom Tide|Metal|stone|4/4|62|50/16|4|heavydrop,downstairs,threes,stopgap|sticks|toms
A
K x...|...x|x...|....
S ....|X...|....|X...
O x...
B
K x...|..xx|x...|..x.
C
O -
R x.x.
K x..x|....|x.xx|....
D
3 x.x.
O -
K x...|x...
Z x...|....|....|....|x...|....|....|....
beat metal-crooked|Crooked Teeth|Metal|anvil|4/4|140|50/16|4|thunder,stopgap,downstairs,heavydrop|sticks|button
A
K! x..x|x.x.|.xx.
S ....|....|X...|....
O x...
B
K! x.xx|.xx.|x.
C
O -
R x...
K! xx.x|.x
D
O -
Z x...
K! x..x|x.x.|.xx.|xxx
)";

constexpr const char* kJazz = R"(
beat jazz-table|Late Table|Jazz|wire|4/4|140|50/16|3|trade,setup,trade,setup|ridelead|tag
A
R x..|x.x
P ...|m..
K g..
S ...|..g?40|..g?30|...
B
S ..g?60|...|.g?40.|..s?50
K g..|g..|g.s?40|g..
C
R x..|x.x|x..|x.x
S ..s|...|..m?60|.g.
K g..|..m?50|g..|g..
D
R x..|x.x|..x|x.x
S ..m|.g?50.|..m|..x?60
K ..m|...|x..|..m?60
Z x..|...|...|...|...|...|...|...|...|...|...|...|...|...|...|...
beat jazz-corridor|Brush Corridor|Jazz|wire|4/4|66|50/16|3|broom,trade,broom,setup|ridelead|tag
A
C m..|...|m..|...
S ..g|m..|..g|m.g
P ...|m..
K s..|...|s..|...
B
R m..|m.s
S ...|m..|..g|m..
C
C -
R x..|x.s
S ..g|...|.gg|..g
D:C
S .gs|..g|.gs|m.g
K s..|..s|s..|..s
beat jazz-roof|Up on the Roof Rack|Jazz|wire|4/4|228|50/16|3|setup,trade,setup,trade|ridelead|tag
A
R x..|x.x
P ...|m..
K g..
B
S ...|..s?50|...|..m?60
K g..|g..|g..|..m?50
C
S ..m|...|..m?70|...
K g..|..x?50|...|..m
D
R x.x|x.x
S ..m|..m|...|..x
Z x..|...|...|...|...|...|...|...|...|...|...|...|...|...|...|...
beat jazz-chairs|Three Chairs|Jazz|wire|3/4|150|50/16|3|waltzswing,waltzswing,waltzswing,waltzswing|threesw|threeswe
A
R x..|x.x|x.x
P ...|m..|...
K m..
B
P ...|m..|m..
S ...|..g|..s?60
C
R x..|x..|x.x
K m..|...|..s
S ..g|..m?60|...
D
R x.x|x.x|x.x
S ..m|...|.g.
K x..|..m|...
beat jazz-corner|Soul Corner|Jazz|timber|4/4|126|54/16|4|snarewalk,hatbreak,lightstick,ghostroll|hatlead|button
A
R x.x.
K x..x|....|x..x|..x.
S ....|x..g|.g..|x...
P ....|m...
B
I ..x.|....|x...|..x.
S ....|x...|....|x..g
C
R -
H xmxm
B x...|x.x.
D
K x..x|..x.|..xx|....
S .g..|x.gg|.g..|x.gx
beat jazz-broom|Broom Shuffle|Jazz|wire|4/4|118|50/16|3|broom,turnback,broom,trade|sticksw|tag
A
S m.g|x.g
K m..|m..
P ...|m..
B
S mgg|x.g|m.g|x.g
C ...|...|...|s..
C
R x..|x.x
S ..g|x.g
D:C
S .gg|x.g|.gg|xgx
K m..|m.s|m..|m.x
beat jazz-drift|Modal Drift|Jazz|wire|6/4|152|50/16|4|sixwide,sixwide,sixwide,sixwide|sixw|sixwend
A
R x...|x.x.|x...|x...|x.x.|x...
P ....|....|m...|....|....|m...
K m...|....|..s.|....|m...|....
B
S ....|..g.|....|x...|....|..g.
C
R x.x.|x...|x.x.|x.x.|x...|x.x.
K x...|..m.|....|m...|..m.|....
S ....|....|..s.|....|x...|...g
D:C
S ..g.|..m.|...g|x...|.g..|m.x.
Z x...|....|....|....|....|....|....|....|....|....|....|....
)";

constexpr const char* kLatin = R"(
beat latin-window|Bossa Window|Latin|timber|4/4|132|50/16|4|lightstick,palms,lightstick,timbales|hatlead|fade
A
K x..x|x..x
I x..x|..x.|..x.|.x..
H xmxm
P ....|m...
B
T xmxm
I ..x.|.x..|x..x|..x.
C
H -
R x.mx|x.mx
D
S ...g|..g.|...g|..gs
I x..x|..x.|...x|..x.
U ....|..x.|....|..xx
beat latin-terrace|Samba Terrace|Latin|palm|4/4|104|50/16|4|palms,timbales,palms,snarewalk|palmlead|palmend
A
K m..x|x..m
T xmmx
S s.gs|.gs.|g.sg|s.gs
B
B x.x.|xx.x|.x.x|x.xx
C
H xsmx
U ..xx|....|..xx|.x..
L x...|x..x|x...|x..x
D
S X.gX|.gX.|gX.g|X.gX
2 ....|....|..x.|x...
B x.xx|.x.x|x.xx|.x.x
beat latin-kitchen|Son Kitchen|Latin|palm|4/4|98|50/16|4|palms,timbales,palms,timbales|palmlead|palmend
A
I x..x|..x.|..x.|x...
U m.x.|m.mm|m.x.|m...
L ....|....|....|..xx
T x.ms
B
B x...|x...|x...|x...
K ...x|..x.|...x|..x.
C
I ..x.|x...|x..x|..x.
B x.xm|x.xm
U msXs|msmm|msXs|ms..
D
1 x..x|..xx|..x.|x.x.
K ...x|..x.
U msXs|mxmm|msXs|mx..
beat latin-stairs|Mambo Stairs|Latin|palm|4/4|196|50/16|2|timbales,palms,timbales,palms|palmlead|palmend
A
I ..x.|x...|x..x|..x.
B x.xx|x.xx|.xx.|xxxx
U m.X.|m.xx
K ...x|..x.
B
1 ....|....|....|..xx
T xm
C
B x.x.
1 xmxx|mxmx|xmxx|mxmx
D
B x.xx|x.xx|.xx.|xxxx
1 X..X|..X.|.X..|X.XX
Z x...|....|....|....|....|....|....|....
beat latin-tile|Corner Tile|Latin|palm|4/4|120|50/16|4|timbales,palms,timbales,palms|palmlead|palmend
A
B x...|x...
T x.mm
U m.m.|X...|m.m.|X...
L ....|....|....|..xx
K ....|..x.|....|..x.
B
H x.x.
1 ....|....|....|x*2.x.
C
U msms|Xsms|msms|Xs..
S ....|....|....|x..x
D
B x...|x.x.|x...|xxx.
K x...|..x.|x...|..x.
1 ..x.|x...|..x.|x..x
beat latin-detour|Songo Detour|Latin|timber|4/4|102|50/16|4|timbales,linear,flurry,palms|hatlead|button
A
K ...x|..x.|...x|..x.
S ..g.|..gg|X.g.|.g.g
B x...|x...
P ....|m...
B
K ...x|..x.|...x|..xx
B x.xx|x.x.|x.xx|x.x.
C
B -
R x.x.|xx.x|.x.x|x.x.
2 ....|...x|....|.x..
D:B
S ..g.|X.gg|x.gX|.g.x
1 ....|....|....|x...
U x..x|..x.
beat latin-yard|Rumba Yard|Latin|palm|4/4|108|50/16|4|palms,palms,timbales,palms|palmlead|palmend
A
I x..x|...x|..x.|x...
L x...|..x.|x...|..x.
U ...x|x...|..xx|....
T x.x.|x.x.
B
U ..Xx|x.s.|..Xx|s.s.
R x.xx|.x.x|x.x.|xx.x
C
1 ..x.|..xx|....|x.x*3.
K ....|..x.|....|..x.
D:B
1 x.xx|..x.|xx.x|..xx
U s.Xx|xsXs|s.Xx|xxXX
beat latin-bell|Long Bell|Latin|palm|12/8|180|50/16|2|bellfill,bellfill,slowtoms,bellfill|belllead|bellend
A
B x.x|.xx|.x.|x.x
K x..|...|x..|...
U ..x|x..|..x|x..
L ...|..x|...|.xx
B
T xmm
K x..|x..
C
U s.x|xs.|s.x|xxs
1 ..x|...|..x|.x.
D
B x.x|xx.|x.x|x.x
3 x..|..x|x..|..x
U xsX|xsX|xsX|xXX
beat latin-lamp|Bolero Lamp|Latin|palm|4/4|84|50/16|4|palms,lightstick,palms,timbales|palmlead|fade
A
T x.mm|x.m.
U m.xx|m.m.|m.x.|m...
L ....|....|....|x.x.
K x...|....|..x.|x...
B
I x...|x.x.|x...|x.x.
C
R m.mm
U msxx|msms|msxs|ms..
D:C
1 ..x.|....|..xx|....
S ....|...g|....|..gm
beat latin-orchard|Merengue Orchard|Latin|palm|4/4|136|50/16|4|palms,timbales,palms,rollup|palmlead|palmend
A
K x...
P x.xx
S s...|s...|s.ss|ssss
U ..x.|..x.
B
B x...
S x...|x...|x.xx|xxxx
C
P xsxs
U ..X.|xxX.
L x...|....|x...|...x
D
3 x...|x...|x.xx|xxxx
B x.xx
C ..x.|..x.
)";

constexpr const char* kReggae = R"(
beat reggae-shore|One Drop Shore|Reggae|pocket|4/4|74|62/16|4|dubrim,downstairs,lightstick,threes|sticks|button
A
K ....|....|x...|....
I ....|....|x...|....
H x.xm
B
S ....|....|X...|....
I ..x.|....|....|..x.
C
O ....|....|....|..x.
H x.xm|x.xm|x.xm|x...
I ..x.|x...|x...|..x.
D
K ....|....|x...|...x
S ....|....|X...|...g
1 ....|....|....|x*2.x.
beat reggae-lane|Rockers Lane|Reggae|pocket|4/4|78|60/16|4|dubrim,threes,downstairs,offcentre|sticks|button
A
K x...|....|x...|....
S ....|....|X...|....
H x.x.
B
K x...|..x.|x...|..x.
I ..x.|x...|....|x...
C
H xmxm
O ..x.|....
D
K x..x|....|x..x|....
S ....|...g|X...|..x.
T x.xm
beat reggae-gate|Steppers Gate|Reggae|pocket|4/4|76|58/16|4|dubrim,rollup,threes,downstairs|sticks|button
A
K x...
S ....|....|X...|....
H x.xm
B
I ..x.|..x.|....|..x.
C
S ....|X...
O ..x.
H x..m
D
S ....|...g|X..g|..g.
T xmxm
1 ....|....|....|..xx
beat reggae-basement|Dub Basement|Reggae|dust|4/4|72|62/16|4|dubrim,stutter,dubrim,threes|sticks|fade
A
K ....|....|x...|....
S ....|....|X...|....
H x.x?70m
I ..x?50.|...x?40|....|x*3?30..x?50
B
K x...|....|x...|..x?60.
O ....|..x?50.|....|....
C
H s.m?60s?40
U ..x?40.|x?30..x?50|..x?50.|.x?40x*3?25.
D
S ....|..x*2?40.|X...|...x*4?30
I x?60..x?50|..x?60.|....|x?40.x*3?50.
beat reggae-platform|Ska Platform|Reggae|pocket|4/4|152|50/16|2|snarewalk,threes,tumble,halfgroove|sticks|button
A
K x.x.
S ..X.
H .X
B
O .X
H x.
C
I .x
H xx
K x..x|x.x.
D
K x.xx|x.x.
O .X
H x.
S ..X.|..Xx
beat reggae-switch|Dancehall Switch|Reggae|copper|4/4|96|50/16|4|rollup,stutter,clapbuild,dropout|floor|machine
A
K x...|x...
S ...x|..x.
H x.x.
B
C ...x|..x.|...x|..x.
H xmxm
C
K x...|....|x...|..x.
U ..x.|x...|..xx|.x..
D
K x..x|x.x.
C ...x|..x.
I ....|...x|....|x*3...
)";

constexpr const char* kHipHop = R"(
beat hiphop-stairwell|Dusty Stairwell|Hip-hop|dust|4/4|90|60/16|4|dropout,snarewalk,hatbreak,stutter|sticks|button
A
K x...|..x.|.xx.|....
S ....|X...|....|X...
H x.m.
B
K x..x|..x.|.xx.|...x
S ....|X..g|....|X...
C
H xmxm
O ....|....|....|..x.
K x...|...x|..x.|....
D
R x...
K x.x.|..x.|.xx.|..x.
S ....|X..g|.g..|X..g
beat hiphop-elevator|Lazy Elevator|Hip-hop|dust|4/4|84|56/16|4|dropout,ghostroll,lightstick,hatbreak|hatlead|button
A
K x...|...x|..x>8.|....
S ....|X>14...|....|X>14...
H x.m.
B
K x..x>10|...x|..x>8.|..x>10.
H x.mm?60
C
I ....|x>14...
S -
T x.xm
D
S ....|X>14..g|.g..|X>14.g.
O ....|..x.|....|..x.
beat hiphop-trunk|Trunk Lid|Hip-hop|copper|4/4|140|50/16|4|dropout,stutter,rollup,dropout|hatlead|machine
A
K x...|...x|..x.|....
C ....|....|x...|....
H x.x.|x.x.|x.x*2.|x.x.
B
H xxx.|x*3.x.|xxx.|x*2x*2x.
K x..x|....|..x.|..x.
C
S ....|....|x...|...m
H x*2.x.|x.x*3.|x.xx|x*4.x.
O ....|..x.|....|....
D
K x...|...x|..xx|...x
H xmx*3m|xmxm|x*2mxm|x*6.x*2.
B ....|x...|....|..x.
beat hiphop-alley|Boom Alley|Hip-hop|dust|4/4|94|58/16|4|snarewalk,dropout,hatbreak,threes|sticks|button
A
K xx..|..x.|..x.|....
S ....|X...|....|X...
H x.x.
B
K xx..|...x|..x.|.x..
C ....|x...
C
R x.x.
H -
K x...|..xx|..x.|....
D
K xx.x|..x.|.xx.|..x.
S ....|X..g|..g.|X...
O ..x.|....|....|..x.
beat hiphop-drill|Drill Corner|Hip-hop|copper|4/4|142|50/16|4|stutter,dropout,rollup,stutter|hatlead|machine
A
K x...|...x|....|..x.
C ....|..x.|....|x...
H x..x|..x.|x..x|..x.
B
H x..x|..x*3.|x..x|..x*2.
K x...|...x|..x.|..x.
C
S ....|..x.|....|x...
I ...x|....|.x..|...x
D
K x..x|...x|x...|..xx
H x*2.xx|..x*3.|x.xx|x*4.x.
beat hiphop-bounce|Bounce Lot|Hip-hop|square|4/4|102|54/16|4|clapbuild,rollup,dropout,stutter|floor|machine
A
K x...|x..x|..x.|....
C ....|x...|....|x...
H x.xx
B
K x..x|x..x|..x.|.x..
B x..x|..x.|x..x|..x.
C
U ..x.|.x..|..x.|xx..
O ..x.
H x...
D
K x.xx|..x.|x.xx|..x.
S ....|x...|....|x.xx
beat hiphop-loop|Sleepy Loop|Hip-hop|dust|4/4|74|62/16|4|lightstick,dropout,lightstick,ghostroll|hatlead|fade
A
K x...|....|.xx.|....
I ....|x>10...
H m.s.|m.sg
B
S ....|x>10...|....|x>10..g
I -
K x..x|....|.xx.|...x?50
C
T m.sm
H -
R m...|m.s?50.
D:B
O ....|....|....|..m?60.
H m.sm|m.sm|m.sm|m...
)";

constexpr const char* kElectronic = R"(
beat electro-warehouse|Warehouse Four|Electronic|square|4/4|130|50/16|4|clapbuild,rollup,stutter,clapbuild|floor|machine
A
K x...
O ..x.
H xm.m
B
C ....|x...
R ..x.
C
I x..x|..x.|..x.|..x.
H xmxm
D
C ....|x...|....|x..x?50
3 ..x.|...x|..x.|.x?60..
Z x...|....|....|....|....|....|....|....|....|....|....|....|....|....|....|....
beat electro-garden|Garden House|Electronic|square|4/4|122|54/16|4|clapbuild,rollup,clapbuild,stutter|floor|machine
A
K x...
C ....|x...
O ..x.
B
T xmxm
H xs.s
C
U x..x|..x.|..x.|xx..
L ....|x...|...x|....
D
B ..x.|x..x|.x..|x.x.
S ....|x...|...g|x..g
beat electro-broken|Broken Step|Electronic|square|4/4|132|62/16|4|stutter,rollup,dropout,clapbuild|hatlead|machine
A
K x...|....|..x.|....
S ....|X...|....|X...
H ..x.|..xx|..x.|x.x.
B
K x..x|....|..x.|...x
O ....|..x.|....|..x.
C
I ...x|...x|.x..|...x
H x.xx|x.x.
D
K x...|..x.|..x.|...x
C ....|x...
H x*2.xx|..x.|x.x*3.|x.xx
beat electro-rails|Liquid Rails|Electronic|timber|4/4|172|50/16|4|ghostroll,snarewalk,stutter,blastout|hatlead|crashout
A
K x...|....|..x.|....
S ....|X...|....|X...
H x.x.
B
S ....|X..g|.g.g|X..g
H xmxm
C
R x.x.
H -
K x..x|....|..x.|...x
D
K x.x.|....|..xx|....
S ..g.|X.gg|.X.g|X..X
O ....|..x.
beat electro-arcade|Arcade Line|Electronic|copper|4/4|116|50/16|4|rollup,stutter,clapbuild,dropout|floor|machine
A
K x...|..x.|..x.|....
S ....|X...
H x.x.
B
C ....|x...|....|x..x
B x.x.|.x.x|..x.|x...
C
H xxxx
O ....|....|....|..x.
K x..x|..x.|..x.|.x..
D
1 ....|....|x...|....
2 ....|....|..x.|....
3 ....|....|....|x.x.
K x...|.xx.|..x.|x...
beat electro-sheet|Sheet Metal|Electronic|iron|4/4|108|50/16|4|heavydrop,rollup,thunder,stutter|floor|machine
A
K x...|x..x|x...|x...
S ....|X...
B x..x|..x.
B
R x...|....|..x.|....
T xxxx
C
K x.xx|..x.|x.xx|..x.
I ...x|....|.x.x|....
D
C ....|x...|....|x.x*3.
Z x...|....|....|....|....|....|....|....
3 ....|..xx|....|....
beat electro-voltage|Slow Voltage|Electronic|copper|4/4|106|50/16|4|clapbuild,rollup,dropout,clapbuild|floor|machine
A
K x...|....|x...|..x.
S ....|X...
H xmxm
B
C ....|x...
O ....|..x.
C
1 ....|....|x...|....
3 ....|....|...x|..x.
K x...|..x.|x...|..x.
D
K x...
B x...|x.x.
T ..x.
beat electro-weight|Half Speed Weight|Electronic|iron|4/4|140|50/16|4|heavydrop,stutter,dropout,rollup|hatlead|machine
A
K x...|....|...x|....
S ....|....|X...|....
H x..x|..x.|x.x.|..x*3.
B
K x..x|....|..x.|..x.
T x..x|..x.
C
K x..x|..x.|..x.|x...
R ....|x...|....|x...
D
K x...|.x..|....|x.x*2.
S ....|....|X...|..x?50.
O ....|..x.|....|..x.
beat electro-polymer|Polymer|Electronic|square|4/4|124|50/16|4|stutter,rollup,stutter,clapbuild|hatlead|machine
A
K! x...|.x..|x.
I! x..x|.x.
H! xsm
S ....|X...
B
U! x..x?70|.
O! ....|...x|...
C
K! x..x|..x
B! x..x|.x..|x..x|.
D:B
T! xs?60m?80|s?50x
L! ..x?70.|x*2?50
C! ....|x...|....|x...|....|x..x
beat electro-motorway|Night Motorway|Electronic|timber|4/4|148|50/16|2|halfgroove,snarewalk,tumble,threes|hatlead|crashout
A
K xx.x|xx.x
S ..X.
H x
B
T x.xm
C
H -
R x
K xx.x|xx.x
D
K xx.x|xxxx
H -
O x.
S ..X.|..Xx
)";

constexpr const char* kOdd = R"(
beat odd-waltz|Orchard Waltz|Odd meters|timber|3/4|108|50/16|4|waltzroll,waltztoms,waltzroll,waltztoms|three|threeend
A
K x...|....|....
S ....|x...|x...
H x.m.
B
K x...|....|..x.
S ....|x...|x..g
C
H -
R x...|x.x.|x.x.
P ....|m...|m...
D
K x..x|....|..x.
S ....|X..g|X...
O x...|....|....
beat odd-harbour|Harbour Six|Odd meters|timber|6/8|174|50/16|4|sixroll,sixtoms,sixroll,sixtoms|six|sixend
A
K x.....|......
S ......|X.....
H x.m.m.
B
K x.....|....x.
S ....g.|X.....
C
H -
R x.m.m.
K x...x.|....x.
D
K x...xx|....x.
S ...g..|X..g.g
O x.....|......
H ..m.m.|x.m.m.
beat odd-doors|Five Doors|Odd meters|wire|5/4|168|50/16|3|fiveswing,fiveswing,fiveswing,fiveswing|fivesw|fiveswe
A
R x..|x.x|x..|x..|x.x
P ...|m..|...|...|m..
K m..|...|...|m..|...
B
S ...|..g|..s|...|..g
C
R x.x|x..|x.x|x..|x.x
S ..m|...|..g|..m|...
K m..|..s|...|m..|..s
D:C
S ..m|.g.|..m|..x|.gs
K x..|...|..m|x..|..m
beat odd-rent|Uneven Rent|Odd meters|stone|5/4|114|50/16|4|fiveroll,fivetoms,fiveroll,fivetoms|five|fiveend
A
K x...|..x.|x...|..x.|....
S ....|X...|....|X...|....
H x.m.
B
K x..x|..x.|x...|..x.|x.x.
S ....|X...|....|X...|...x
C
H -
R x.x.
K x...|..x.|..x.|....|x...
S ....|X...|....|....|X...
D:B
H -
O x...
3 ....|....|....|....|x.xx
beat odd-eighth|Missing Eighth|Odd meters|timber|7/8:2+2+3|136|50/16|4|sevenroll,seventoms,sevenroll,seventoms|seven|sevenend
A
K x...|....|x.....
S ....|X...|....X.
H x.
B
K x..x|....|x.x...
S ....|X..g|....X.
C
H -
R x.
K x...|..x.|x.....
P ....|m...|....m.
D
H xm
K x..x|..x.|x.xx..
S .g..|X..g|.g..X.
beat odd-balkan|Seven Kerchiefs|Odd meters|palm|7/8:3+2+2|210|50/16|2|sevenroll,seventoms,sevenroll,seventoms|seven|sevenend
A
L x..|..|x.
U ..x|x.|.x
T xmm|xm|xm
B
K x..|x.|x.
B x.x|x.|xx
C
U .xx|xx|xx
S ..g|x.|xg
D:B
U s.X|xs|Xx
1 ...|..|xx
beat odd-week|Long Week|Odd meters|stone|7/4|122|50/16|4|sevenlong,sevenlong,sevenlong,sevenlong|sevenl|sevenlend
A
K x...|....|x...|....|x.x.|....|....
S ....|X...|....|X...|....|X...|....
H x.x.
B
K x..x|....|x...|..x.|x.x.|....|..x.
S ....|X...|....|X...|....|X...|...x
C
H -
R x.x.
K x...|..x.|..x.|....|x...|..x.|....
D
H -
O x...
K x..x|..x.|x..x|..x.|x.x.|..x.|x.x.
S ....|X...|....|X...|....|X...|X.xx
beat odd-lamps|Nine Lamps|Odd meters|palm|9/8:2+2+2+3|216|50/16|2|nineroll,nineroll,nineroll,nineroll|nine|nineend
A
L x.|..|x.|...
U ..|x.|..|x.x
T xm|xm|xm|xmm
B
K x.|x.|x.|x..
I ..|x.|..|x..
C
U .x|xx|.x|xxx
B x.|x.|x.|x.x
D:B
U sX|xs|sX|xXx
1 ..|..|.x|..x
beat odd-eleven|Eleven Tracks|Odd meters|anvil|11/8:3+3+3+2|176|50/16|4|elevenroll,elevenroll,elevenroll,elevenroll|eleven|elevenend
A
K x...x.|......|x...x.|....
S ......|X.....|......|X...
H x.
B
K x.xxx.|......|x.xxx.|..x.
C
H -
R x.x.x.|x.x.x.|x.x.x.|x.x.
K x..x..|x..x..|x..x..|x.x.
D
H -
O x.....|x.....|x.....|x...
K x.xx.x|x.xx.x|x.xx.x|xxxx
beat odd-quick|Quick Five|Odd meters|pocket|5/8:3+2|196|50/16|4|fiveeight,fiveeight,fiveeight,fiveeight|fivee|fiveeend
A
K x...x.|....
S ......|X...
H x.
B
K x..xx.|...x
S ..g...|X.g.
C
H -
R x.
K x.....|..x.
D
H xm
S ..g..g|X..x
K x..xx.|..x.
beat odd-thirteen|Thirteen Steps|Odd meters|pocket|13/8:3+3+3+2+2|184|50/16|4|thirteenroll,thirteenroll,thirteenroll,thirteenroll|thirteen|thirteenend
A
K x...x.|......|x...x.|....|x...
S ......|X.....|......|X...|....
H x.
B
K x..xx.|....x.|x...x.|....|x.x.
S ......|X..g..|......|X..g|....
C
H -
R x.
B x.....|x.....|x.....|x...|x...
D
H xm
K x..x..|..x...|x..x..|..x.|x.x.
S ..g...|X..g.g|..g...|X.g.|...x
beat odd-fifteen|Fifteen Cents|Odd meters|pocket|15/8:2+2+2+2+2+2+3|208|50/16|4|fifteenroll,fifteenroll,fifteenroll,fifteenroll|fifteen|fifteenend
A
K x...|....|x.x.|....|x...|....|x.....
S ....|X...|....|X...|....|X...|....X.
H x.
B
K x..x|....|x.x.|...x|x...|..x.|x.x...
S ....|X..g|....|X...|.g..|X...|....X.
C
H -
R x.
K x...|..x.|..x.|....|x...|..x.|x.....
D
H xm
S ..g.|X..g|..g.|X..g|..g.|X..g|..g.X.
O ....|....|....|....|....|....|..x...
)";

const std::string kLetters = "KSICHOP123ZRBTUL";

std::vector<std::string> split (const std::string& s, char at)
{
    std::vector<std::string> out;
    std::istringstream in (s);
    for (std::string part; std::getline (in, part, at);) out.push_back (part);
    return out;
}

int stepsPerBar (const DrumMeter& m, int grid) { return (int) std::lround (m.quarters() * grid); }

class Loader
{
public:
    explicit Loader (std::string* errors) : errors_ (errors) {}

    void read (const char* text)
    {
        std::istringstream in (text);
        for (std::string line; std::getline (in, line);)
        {
            if (line.empty()) continue;
            if (line.size() > 5 && line.compare (0, 5, "beat ") == 0) { finish(); beat (line.substr (5)); }
            else if (line[0] >= 'a' && line[0] <= 'z') { finish(); part (line); }
            else if (line.size() == 1 || line[1] == ':') variation (line);
            else track (line);
        }
        finish();
    }

    std::vector<DrumPattern> patterns;

private:
    void fail (const std::string& why)
    {
        ok_ = false;
        if (errors_ != nullptr) *errors_ += name_ + ": " + why + '\n';
    }

    static void clear (DrumSection& s)
    {
        s = {};
        for (size_t t = 0; t < s.tracks.size(); ++t) s.tracks[t].sound = (int) t;
    }

    void part (const std::string& line)
    {
        const auto w = split (line, ' ');
        name_ = line;
        if (w.size() < 4 || ! drumMeterFromText (w[2], meter_)) return fail ("bad header");
        kind_ = 'p';
        partName_ = w[1];
        clear (section_);
        section_.stepsPerQuarter = std::atoi (w[3].c_str());
        section_.bars = w.size() > 4 ? std::atoi (w[4].c_str()) : 1;
        target_ = &section_;
    }

    void beat (const std::string& line)
    {
        const auto w = split (line, '|');
        name_ = line.substr (0, line.find ('|'));
        ok_ = true;
        if (w.size() != 11) return fail ("bad header");
        kind_ = 'b';
        pattern_ = {};
        for (auto& s : pattern_.sections) clear (s);
        pattern_.id = w[0]; pattern_.name = w[1]; pattern_.genre = w[2]; pattern_.kit = w[3];
        if (! drumMeterFromText (w[4], pattern_.meter)) return fail ("bad meter");
        pattern_.bpm = std::atoi (w[5].c_str());
        pattern_.swing = (float) std::atoi (w[6].c_str());
        pattern_.swingUnit = w[6].size() > 2 && w[6].substr (w[6].size() - 2) == "/8" ? 8 : 16;
        grid_ = std::atoi (w[7].c_str());
        const auto fills = split (w[8], ',');
        if (fills.size() != 4) return fail ("four fills are needed");
        for (int i = 0; i < 4; ++i) use (kFillA + i, fills[(size_t) i]);
        use (kIntro, w[9]);
        use (kEnding, w[10]);
        meter_ = pattern_.meter;
        target_ = nullptr;
    }

    void use (int section, const std::string& name)
    {
        const auto it = parts_.find (name);
        if (it == parts_.end()) return fail ("there is no part called " + name);
        if (std::abs (it->second.quarters - pattern_.meter.quarters()) > 1.0e-9) return fail ("the metre of " + name + " does not fit");
        pattern_.sections[(size_t) section] = it->second.section;
    }

    void variation (const std::string& line)
    {
        const int to = line[0] - 'A', from = line.size() > 2 ? line[2] - 'A' : 0;
        if (kind_ != 'b' || to < 0 || to > 3 || from < 0 || from > 3) return fail ("unexpected " + line);
        auto& s = pattern_.sections[(size_t) to];
        if (to > 0) s = pattern_.sections[(size_t) from];
        s.stepsPerQuarter = grid_;
        s.bars = 1;
        target_ = &s;
        fit();
    }

    void track (const std::string& line)
    {
        const size_t index = kLetters.find (line[0]), blank = line.find (' ');
        if (index == std::string::npos || blank == std::string::npos || target_ == nullptr) return fail ("unexpected " + line);
        auto& t = target_->tracks[index];
        std::string steps = line.substr (blank + 1), why;
        if (steps == "-") { t = {}; t.sound = (int) index; fit(); return; }
        const bool repeat = steps.back() == '+';
        if (repeat) steps.pop_back();
        if (! drumStepsFromText (steps, t, why)) return fail (line + ": " + why);
        t.sound = (int) index;

        const int bar = stepsPerBar (meter_, target_->stepsPerQuarter);
        if (kind_ == 'p')
        {
            const int all = bar * target_->bars;
            if (t.length > all || (repeat && all % t.length != 0)) return fail (line + ": wrong length");
            if (! repeat) t.length = all;
            if (all > kDrumSteps) return fail ("too long");
            return;
        }
        fit();
        if (line[1] != '!' && t.length > bar && t.length % bar != 0) fail (line + ": wrong length");
        if (line[1] != '!' && t.length < bar && bar % t.length != 0) fail (line + ": wrong length");
    }

    // The longest line decides how many bars the section has.
    void fit()
    {
        const int bar = stepsPerBar (meter_, target_->stepsPerQuarter);
        int bars = 1;
        for (size_t i = 0; i < target_->tracks.size(); ++i)
        {
            const auto& t = target_->tracks[i];
            if (! t.silent() && t.length % bar == 0) bars = std::max (bars, t.length / bar);
        }
        target_->bars = bars;
    }

    // An empty row is as long as the section, so that a step entered there stays in time
    // in every metre.
    static void evenRows (DrumSection& s, const DrumMeter& meter)
    {
        const int all = std::clamp (stepsPerBar (meter, s.stepsPerQuarter) * s.bars, 1, kDrumSteps);
        for (auto& t : s.tracks) if (t.silent()) t.length = all;
    }

    void finish()
    {
        if (kind_ == 'p') { evenRows (section_, meter_); parts_[partName_] = { meter_.quarters(), section_ }; }
        if (kind_ == 'b' && ok_) { for (auto& s : pattern_.sections) evenRows (s, pattern_.meter); sanitise (pattern_); patterns.push_back (pattern_); }
        kind_ = 0;
        target_ = nullptr;
        ok_ = true;
    }

    struct Part { double quarters = 4.0; DrumSection section; };
    std::map<std::string, Part> parts_;
    std::string* errors_;
    std::string name_, partName_;
    DrumMeter meter_;
    DrumSection section_;
    DrumSection* target_ = nullptr;
    DrumPattern pattern_;
    int grid_ = 4;
    char kind_ = 0;
    bool ok_ = true;
};
} // namespace

std::vector<DrumPattern> factoryDrumPatterns (std::string* errors)
{
    // Several hundred kilobytes of sections: too much for a small thread's stack.
    const auto loader = std::make_unique<Loader> (errors);
    for (const char* text : { kFills, kRock, kBlues, kFunk, kMetal, kJazz, kLatin, kReggae, kHipHop, kElectronic, kOdd }) loader->read (text);
    return std::move (loader->patterns);
}
} // namespace mr
