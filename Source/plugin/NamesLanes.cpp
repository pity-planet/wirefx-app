// What players type for the amplifiers of LaneAmp.h.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesLanes (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "amp.rapture-three", "XTC|Bogner XTC|XTC 101B|Bogner 101B|101B|Ecstasy|Bogner Ecstasy|Ecstacy|Ecstasy Green|Ecstasy Blue|Ecstasy Red|Ecstasy Plexi|보그너|보그너 엑스터시|엑스터시" },
        { "amp.thick-british-two", "Rockerverb|Orange Rockerverb|RV100|RK100|RK100H|RV100 MK3|Rockerverb MK3|Rockerverb 50|Rockerverb Clean|Rockerverb Dirty|Orange RV|오렌지|오렌지 락커버브|락커버브" },
        { "amp.cascade-four-three", "Mark 4|Mark4|Mk IV|MkIV|MK4|Mesa Mark 4|Boogie Mark IV|Mesa Mark IV|Mark IV Lead|Mark IV Rhythm|Mark IV EQ|Mark IV graphic EQ|Mesa five band EQ|Mesa EQ|메사 마크4|마크 4|마크포" },
        { "amp.three-lane-100", "Recto|Dual Recto|Dual Rec|3 channel Recto|3ch Recto|Three channel Rectifier|Mesa Recto|Mesa Rectifier|Triple Rectifier|Triple Rec|Triple Recto|Mesa Triple Rectifier|150 watt Rectifier|Rectifier|메사|메사부기|렉티파이어|듀얼 렉티파이어|듀얼렉" },
        { "amp.striped-three", "5150III|5150 III|5150 3|5153|EVH|EVH 5150|EVH 5153|EVH III|Eddie Van Halen|Van Halen amp|5150III green|5150III blue|5150III red|에디 반 헤일런|반헤일런 앰프|이브이에이치" },
        { "amp.black-combo-22", "DR|DRRI|65 DR|Deluxe|Deluxe Reverb|65 Deluxe Reverb|Blackface Deluxe|Fender Deluxe|AB763|Deluxe Reverb vibrato|Deluxe Reverb tremolo|펜더 디럭스 리버브|디럭스 리버브|블랙페이스" },
        { "amp.black-combo-85", "TR|TRRI|65 Twin|Twin|Twin Reverb|65 Twin Reverb|Blackface Twin|Fender Twin|Twin Reverb vibrato|Twin Reverb tremolo|펜더 트윈 리버브|트윈 리버브|Blackface Showman|Dual Showman AB763|Dual Showman AA763" },
        { "amp.chapel-thirty", "AC30|AC-30|AC 30|AC30TB|AC30/6|AC30 TB|Top Boost|AC30 Top Boost|AC30 Normal|AC30 Brilliant|AC30 vibrato|AC30 tremolo|Vib/Trem|Vox AC30|복스 AC30|복스" },
        { "amp.twin-lead-100", "DSL|DSL100|DSL 100|JCM2000|JCM 2000|JCM2000 DSL|DSL100 head|Dual Super Lead|Classic Gain|Ultra Gain|Marshall DSL|DSL Crunch|DSL Lead 1|DSL Lead 2|마샬 DSL|마샬 디에스엘|디에스엘 100|마샬 JCM2000" },
        { "amp.quad-lead-100", "JVM|JVM410|JVM410H|JVM 410|JVM410C|JVM4|Marshall JVM|JVM OD1|JVM OD2|JVM Crunch|JVM Clean|마샬 JVM|마샬 제이브이엠|제이브이엠" },
        { "amp.nineties-lead-100", "JCM900|JCM 900|900|4100|4101|4102|JCM900 4100|Hi Gain Dual Reverb|Dual Reverb|JCM900 Dual Reverb|Marshall 900|마샬 JCM900|마샬 900|제이씨엠 900" },
        { "amp.two-cone-120", "JC|JC120|JC-120|JC 120|JC-120UT|JC-120JT|JC-120U|Jazz Chorus|Jazz Chorus 120|JC chorus|JC-120 chorus|JC-120 vibrato|JC-120 distortion|Roland Jazz Chorus|Roland JC|Roland 120|롤랜드 JC-120|롤랜드 재즈 코러스|재즈 코러스|제이씨 120|재코" },
        { "amp.chapel-fifteen", "AC15|AC-15|AC 15|Vox AC15|EF86|AC15 vibrato|AC15 tremolo|복스 AC15" },
        { "amp.triple-lead-100", "TSL|TSL100|TSL 100|TSL122|TSL 122|JCM2000 TSL|JCM2000 TSL100|Triple Super Lead|Marshall TSL|TSL Clean|TSL Crunch|TSL Lead|Virtual Power Reduction|VPR|마샬 TSL|마샬 티에스엘|티에스엘 100" },
        { "amp.rack-four", "JMP-1|JMP1|JMP 1|Marshall JMP-1|Marshall JMP1|JMP-1 OD1|JMP-1 OD2|JMP-1 Clean|MIDI preamp|Valve MIDI Preamp|rack preamp|Bass Shift|마샬 JMP-1|제이엠피 원|마샬 랙 프리앰프" },
        { "amp.london-200", "Major|Marshall Major|Major 200|Marshall 200|200 watt Marshall|Marshall 200W|1967 Major|1967 Lead|1978|1978 Bass|The Pig|Pig|KT88 Marshall|마샬 메이저|마샬 200와트" },
        { "amp.two-range-100", "Vintage Modern|VM|2466|Marshall 2466|2266|2266C|2466H|Vintage Modern 100|Vintage Modern 50|Body Detail|KT66|마샬 빈티지 모던|빈티지 모던|마샬 2466" },
        { "amp.hybrid-100", "Valvestate|Valve State|8100|Marshall 8100|Valvestate 100|8080|Valvestate 80|V80|Valvestate 8080|Valvestate OD1|Valvestate OD2|Contour|마샬 밸브스테이트|밸브스테이트" },
        { "amp.show-head-85", "Dual Showman|Fender Dual Showman|Showman|Fender Showman|Double Showman|Single Showman|Blonde Showman|Brownface Showman|Cream Showman|Showman 6G14|6G14|6G14-A|6G14A|Dual Showman 6G14-A|harmonic vibrato amp|Dick Dale|surf amp|펜더 듀얼 쇼맨|펜더 쇼맨|듀얼 쇼맨|쇼맨" },
        { "amp.road-combo-40", "HRD|Hot Rod Deluxe|Hot Rod|HotRod|Fender Hot Rod|Fender HRD|More Drive|펜더 핫로드 디럭스|핫로드 디럭스|핫로드|핫 로드" },
        { "amp.block-letter-two", "6505+|6505 plus|6505+ head|Peavey 6505+|Peavey 6505 Plus|5150 II|5150II|5150 2|5150-2|EVH 5150 II|Peavey 5150 II|피비 6505+|피비 5150 II|6505 플러스" },
        { "amp.block-letter-120", "6505|Peavey 6505|Peavey 5150|피비 6505|피비 5150|피비" },
        { "amp.cold-steel-100", "RG100|RG-100|RG80|RG-80|Randall|Randall RG100|Randall RG80|Randall RG|solid state metal|랜달|랜달 RG100|랜달 RG80|랜들" },
        { "amp.two-ten-40", "JC40|JC-40|JC 40|Jazz Chorus 40|Jazz Chorus-40|Roland JC40|Roland Jazz Chorus 40|small Jazz Chorus|롤랜드 JC-40|재즈 코러스 40|제이씨 40|작은 재코" },
        { "amp.london-lead", "1959|Marshall 1959|1959X|Super Lead|Superlead|Plexi|Plexi 100|100 watt Plexi|JMP100|JMP 100|1959 Mark II|마샬 1959|슈퍼 리드|1987|Marshall 1987|1987X|JMP50|JMP 50|JMP50 Lead|Plexi 50|50 watt Plexi|50W Plexi|Lead 50|Marshall 50|Small Box|1987 Mark II|마샬 1987|마샬 플렉시|플렉시 50|플렉시" },
        { "amp.london-breaker-45", "1962|Marshall 1962|Bluesbreaker|Blues Breaker|BB combo|Beano|Beano amp|1962HW|1961|JTM45 combo|JTM45 tremolo|Bluesbreaker tremolo|KT66|마샬 1962|블루스브레이커|블루스 브레이커" },
        { "amp.london-eighteen", "1974|1974X|Marshall 1974|18 watt|18W|18 Watter|Marshall 18W|1973|1973X|1958|1958X|EL84 Marshall|18 watt tremolo|마샬 18와트|마샬 1974" },
        { "amp.split-lead", "2205|2210|JCM800 2205|JCM800 2210|JCM 800|JCM800|JCM800 split channel|Split Channel|4210|4211|4212|JCM800 reverb|Boost channel|마샬 JCM800|제이씨엠800|마샬 2205|마샬 2210" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
