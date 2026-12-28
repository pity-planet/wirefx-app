// What players type for the modulation pedals that were asked for by name, and for one that was
// there already under another number. Short forms, both ways of writing, and names in
// Korean; where a Korean name holds a word that Search.cpp translates, it stands there.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesD (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
    { "modulation.slate-flanger", "MXR Flanger|MXR M-117|M117|M-117|MXR M117 Flanger|1976 MXR Flanger" },
    { "modulation.tide-chorus", "SmallClone|EHX Small Clone|Neo Clone|Nano Clone|EH4600|EH 4600" },
    { "modulation.apricot-phaser", "Phase45|MXR 45|M105|M-105|MXR M105|CSP105|CSP-105" },
    { "modulation.tangerine-phaser", "Phase100|MXR 100|M107|M-107|MXR M107" },
    { "modulation.shingle-phaser", "BadStone|EHX Bad Stone|EH5800|EH 5800|배드스톤|배드 스톤" },
    { "modulation.single-tower-phaser", "Phasor 2|Phaser II|Phaser 2|Mutron Phasor II|Mu-Tron Phasor|Mutron Phaser|뮤트론" },
    { "modulation.three-speed-phaser", "PS1|PS-1A|PS1A|PS-1B|PS1B|Oberheim PS-1|Oberheim Phase Shifter|Maestro Phaser|마에스트로" },
    { "modulation.clover-phaser", "PH1R|PH-1|PH1|BOSS PH-1|BOSS Phaser" },
    { "modulation.marina-chorus", "CE3|BOSS CE3|BOSS Chorus" },
    { "modulation.second-self-chorus", "CloneTheory|EHX Clone Theory|Stereo Clone Theory|EH1317" },
    { "modulation.four-way-chorus", "EHX Polychorus|Poly Chorus|Stereo Polychorus|Echoflanger|Echo Flanger|EHX Echoflanger|EH7700|EH-7700" },
    { "modulation.skerry-chorus", "TC SCF|SCF Gold|TC Stereo Chorus|TC Chorus|TC Chorus Flanger" },
    { "modulation.cornflower-chorus", "CS9|Ibanez CS9|Maxon CS-9|Maxon CS9|Ibanez Chorus" },
    { "modulation.mustard-flanger", "FL9|Ibanez FL9|Maxon FL-9|Maxon FL9|FL5|Ibanez FL5|Ibanez Flanger" },
    { "modulation.walnut-phaser", "MF103|Moogerfooger MF-103|Moogerfooger Phaser|Moog Phaser|12 Stage Phaser|MF-103S|무그|무거푸거" },
    { "modulation.crossed-lamps-phaser", "Doppelgänger|Lovetone|ThorpyFX Pulse Doppler|도플갱어" },
    { "modulation.porchlight-tremolo", "TRM1|TRM-1|Demeter Tremolo|Demeter|트레뮬레이터" },
    { "modulation.lighthouse-tremolo", "Supatrem|Supa Trem|Supa-Trem Jr|ST-1|Fulltone Tremolo|수파트렘" },
    { "modulation.undertow-chorus", "Julia V2|Walrus Julia|Julianna|줄리아" },
    { "modulation.rotary-stage", "Ventilator II|Mini Vent|Neo Ventilator|Vent|Leslie Simulator|벤틸레이터" },
    { "modulation.rotary-four", "RT20|BOSS Rotary|Rotary Ensemble|Leslie Simulator" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
