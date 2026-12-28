#include "Kinds.h"

#include <map>
#include <sstream>

using namespace onShelf;

namespace
{
// Ids stand without their family when it is the one of the category; "other.id" otherwise.
struct Row { const char* category; const char* kind; const char* ids; };
const Row rows[] {
    // What is made for the bass has categories of its own, and stands nowhere else.
    { "bass-amp", "Tube", "amp.flip-top-30 amp.stadium-300 amp.stadium-classic amp.stadium-anniversary amp.silver-panel-bass amp.silver-panel-100 amp.panel-bass-300 amp.twelve-pack-bass amp.valve-200 amp.british-bass-master" },
    { "bass-amp", "Solid State and Hybrid", "amp.studio-hybrid-400 amp.studio-hybrid-900 amp.touring-1200 amp.rock-solid-800 amp.rack-rigid amp.little-four-band amp.definition-650 amp.brick-tube-750 amp.carbine-900 amp.fet-tower-750 amp.small-terror-500 amp.blue-line-360 amp.graphic-300 amp.two-channel-rack" },
    { "bass-amp", "General", "amp.neutral-bass amp.flat-bass amp.upright-bass amp.clear-bass-drive amp.bass-guitar-clean amp.bass-guitar-crunch amp.bass-guitar-drive amp.bass-guitar-metal" },
    { "bass-amp", "Preamp", "amp.dark-seven amp.gain-hammer amp.lift-and-shape" },
    { "bass-drive", "Overdrive", "drive.copper drive.umber drive.kelp drive.low drive.estuary drive.copal drive.lagoon drive.split drive.boulder drive.thicket" },
    { "bass-drive", "Distortion", "drive.twin-ridge drive.strata drive.delta drive.driftwood drive.low-dist drive.low-iron drive.register-bass dynamics.split-grain" },
    { "bass-drive", "Preamp", "drive.cobalt drive.pier drive.quay drive.harbor drive.velvet" },
    { "bass-fuzz", "Fuzz", "fuzz.trench fuzz.fork fuzz.kelp drive.hollow fuzz.tundra" },
    { "bass-compressor", "Compressor", "dynamics.opto-bass dynamics.three-band dynamics.low-control dynamics.register-bass" },
    { "bass-compressor", "Swell", "dynamics.slow-bow-bass" },
    { "bass-eq", "Graphic", "filter.eq-bass4 filter.eq-bass6 filter.eq-bass7" },
    { "bass-filter", "Wah", "filter.wah-bassq filter.wah-lowkeep filter.wah-expression" },
    { "bass-filter", "Envelope", "filter.env-touch filter.cross-sweep filter.talking-pair" },
    { "bass-modulation", "Chorus", "modulation.mirror-chorus filter.bass-chorus" },
    { "bass-modulation", "Flanger", "filter.bass-flanger" },
    { "bass-pitch", "Octave", "pitch.deep-range pitch.twin-sub pitch.upper-band" },
    { "bass-pitch", "Synth", "pitch.basalt pitch.four-lines pitch.held-bass pitch.twin-low" },
    { "bass-pitch", "Another Bass", "pitch.fretless filter.upright-bass" },

    { "compressor", "Pedal", "dynamics.ota-squash dynamics.shunt-jfet dynamics.vca-sustain dynamics.photo-sustain dynamics.ota-blend dynamics.clean-comp dynamics.pedal-voices dynamics.register-sustain dynamics.fixed-slope dynamics.rising-slope dynamics.boost-comp" },
    { "compressor", "Pedal", "dynamics.buffered-sustain dynamics.trimmed-squash dynamics.photo-tilt dynamics.valve-lights dynamics.fet-parallel" },
    { "studio-compressor", "FET", "dynamics.fet-limiter dynamics.fet-limiter-stereo" },
    { "studio-compressor", "Optical", "dynamics.optical-leveler" },
    { "studio-compressor", "VCA", "dynamics.bus-vca dynamics.rms-vca dynamics.peak-dual-release" },
    { "studio-compressor", "Tube", "dynamics.vari-mu" },
    { "studio-compressor", "Limiter", "dynamics.lookahead-limiter dynamics.multi-limiter dynamics.mastering" },
    { "gate", "Noise Gate", "dynamics.soft-gate dynamics.hard-gate dynamics.tight-gate dynamics.two-step-expander dynamics.decay-keeper dynamics.rack-shutter" },
    { "eq", "Graphic", "filter.eq-graphic10 filter.eq-gyrator10 filter.eq-octave7 filter.eq-coil5" },
    { "eq", "Graphic", "filter.eq-compact7 filter.eq-small6" },
    { "eq", "Tone Shaping", "filter.eq-tone3 filter.eq-quick3 filter.tone-contour filter.attack-enhancer" },
    { "studio-eq", "Parametric", "filter.eq-param2 filter.eq-param3 filter.eq-param6" },
    { "studio-eq", "Shelf and Cut", "filter.eq-twinshelf filter.eq-tilt filter.slope-cut utility.exit-eq" },
    { "wah", "Pedal Wah", "filter.wah-ring filter.wah-cube filter.wah-cup filter.wah-buffered filter.wah-bright filter.wah-deep filter.wah-low filter.wah-wide filter.wah-dark filter.wah-straight filter.wah-studio filter.wah-reso filter.mirror-wah filter.step-wah" },
    { "wah", "Pedal Wah", "filter.wah-shutter filter.wah-spring" },
    { "wah", "Auto-Wah", "filter.env-opto filter.env-follow filter.env-rack filter.env-bloom filter.lfo-sweep" },
    { "wah", "Auto-Wah", "filter.env-duck filter.env-current filter.env-coil filter.env-chopped filter.env-tongue filter.env-course" },
    { "filter", "Synth Filter", "env-ladder dice resonator-bank lfo-pulse seven-orbits parked split-motion" },
    { "filter", "Talk Box", "vowel-shift tube-talk vowel-pluck" },
    { "boost", "Boost", "drive.linen drive.poppy drive.heather drive.drizzle drive.ridge drive.mid-push drive.clear-push drive.top-push" },
    { "boost", "Boost", "drive.tamarisk drive.saffron" },
    { "overdrive", "Overdrive", "drive.moss drive.amber drive.cedar drive.fern drive.maple drive.thistle drive.juniper drive.juniper-pair drive.ember drive.birch drive.clay drive.willow drive.lantern drive.dune drive.sorrel drive.alley drive.cliff drive.foundry drive.plain drive.round drive.grain drive.register drive.forward drive.workshop drive.morph drive.tansy drive.hazel drive.yarrow drive.rowan drive.cypress drive.redwood drive.sequoia drive.bluebell drive.bindweed drive.lupin drive.marigold drive.hawthorn drive.twinflower drive.foxglove" },
    { "overdrive", "Overdrive", "drive.saxifrage drive.arboretum drive.marram drive.larkspur drive.bramble drive.sumac drive.verbena drive.catkin drive.teasel drive.mimosa drive.yucca drive.clover drive.bulrush drive.sprig" },
    { "overdrive", "Overdrive", "drive.foehn drive.zephyr drive.tramontane drive.cierzo drive.norther drive.solano" },
    // A preamplifier is no overdrive: those that are the front of an amp stand beside the amps, those out of a console, a recorder or a rack in the studio.
    { "guitar-preamp", "Pedal", "drive.cairn drive.alder drive.mistral drive.reliquary drive.levanter drive.hornbeam" },
    { "studio-preamp", "Console", "drive.ironstone drive.larch drive.beacon" },
    { "studio-preamp", "Tube", "amp.tube-mic-channel amp.valve-di" },
    { "studio-preamp", "Tape", "drive.cassia drive.ferric" },
    { "distortion", "Distortion", "drive.slate drive.shale drive.basalt drive.granite drive.flint drive.brick drive.pebble drive.gravel drive.quartz drive.monsoon drive.workhorse drive.even-hand drive.broad drive.singing drive.register-dist drive.quarry drive.chert drive.loess drive.gabbro drive.agate" },
    { "distortion", "Distortion", "drive.scoria drive.tephra drive.gneiss drive.porphyry drive.pumice drive.harmattan drive.kona drive.williwaw drive.papagayo drive.tehuano" },
    { "distortion", "Metal", "drive.canyon drive.glacier drive.needle drive.anvil drive.iron drive.heavy-finish drive.moraine drive.ravine drive.simoom drive.buran" },
    { "distortion", "Lo-Fi", "drive.paper-horn drive.grid drive.sedge drive.fray" },
    { "amp", "High Gain", "rapture-three cascade-four-three three-lane-100" },
    { "amp", "Crunch", "thick-british-two" },
    { "amp", "High Gain", "striped-three" },
    { "amp", "American", "black-combo-22 black-combo-85" },
    { "amp", "British Class A", "chapel-thirty chapel-fifteen" },
    { "amp", "High Gain", "twin-lead-100 quad-lead-100 nineties-lead-100" },
    { "amp", "Clean", "two-cone-120" },
    { "amp", "Crunch", "london-lead london-breaker-45 london-eighteen split-lead" },
    { "amp", "High Gain", "triple-lead-100 rack-four hybrid-100" },
    { "amp", "Crunch", "two-range-100 london-200" },
    { "amp", "American", "road-combo-40" },
    { "amp", "American", "show-head-85" },
    { "amp", "High Gain", "block-letter-two cold-steel-100" },
    { "amp", "Clean", "two-ten-40" },
    // Wampler
    { "compressor", "Pedal", "dynamics.capstan" },
    { "compressor", "Pedal", "dynamics.bare-lamp" },
    // Compressors for the bass.
    // Bass preamplifiers and direct boxes: amp/LaneTwoBoosts.cpp, LaneStill.cpp, LaneHarvest.cpp, LaneSixCurves.cpp.
    { "bass-amp", "Preamp", "amp.two-boosts amp.still-house amp.harvest-bass amp.six-curves" },
    { "bass-amp", "Preamp", "amp.red-brick" },
    { "bass-drive", "Preamp", "drive.obelisk" },
    { "bass-compressor", "Compressor", "dynamics.deep-river dynamics.four-rungs dynamics.parted-strings dynamics.broad-crossing" },
    { "bass-compressor", "Compressor", "dynamics.still-engine" },
    { "studio-compressor", "VCA", "dynamics.stop-line dynamics.three-falls" },
    { "overdrive", "Overdrive", "drive.bowline drive.halyard drive.carrick" },
    { "distortion", "Distortion", "drive.bulwark" },
    { "distortion", "Metal", "drive.marlinspike" },
    { "overdrive", "Overdrive", "drive.mizzen drive.sheepshank drive.foresail drive.mainsail" },
    { "fuzz", "Classic", "drive.hawser" },
    // Keeley
    { "boost", "Boost", "drive.sickle" },
    { "overdrive", "Overdrive", "drive.tandem" },
    { "fuzz", "Classic", "fuzz.penumbra" },
    // Whole pedals that stood here in pieces: drive/registerWhole.cpp, filter/Switchyard.cpp, filter/TreadleTrio.cpp.
    { "overdrive", "Overdrive", "drive.escarpment" },
    { "distortion", "Distortion", "drive.cathedral" },
    { "distortion", "Metal", "drive.plumbline" },
    { "wah", "Pedal Wah", "filter.treadle-trio" },
    // Five whole pedals of one maker: dsp/effects/strymon.
    { "modulation", "Tremolo", "tide-and-tank" },
    { "modulation", "All-in-One", "twelve-winds" },
    { "overdrive", "Overdrive", "drive.four-weirs drive.two-suns" },
    { "amp", "All-in-One", "three-and-room" },
    { "filter", "Synth Filter", "switchyard" },
    { "fuzz", "Classic", "clay shale anvil reed tinder drive.nettle scree" },
    { "fuzz", "Classic", "bellows forge tongs bramble hornet rasp ochre triptych" },
    { "fuzz", "Big Muff", "loam heather marl peat tuff" },
    { "fuzz", "Big Muff", "moor brine turf" },
    { "fuzz", "Octave", "kestrel wisp fjord siren" },
    { "fuzz", "Octave", "tempest flock thresher merlin rocker ebb" },
    { "fuzz", "Octave", "cellar" },
    { "fuzz", "Experimental", "geyser contrail quarry workbench arc cicada sawmill" },
    { "fuzz", "Experimental", "simmer rind tether" },
    { "amp", "American", "pocket-tweed wide-tweed four-ten-tweed black-panel-12 black-panel-22 black-panel-40 black-panel-pro black-panel-85 pentode-tweed-15 modern-tweed-15 two-era-20 single-six-10 catalogue-60 charlie-18 high-pass-tweed" },
    { "amp", "British Class A", "pentode-15 pentode-30 top-boost-30 top-boost-modern class-a-30 compact-british-25 pentode-sixty-six twin-voice-15 chime-open open-loop-30" },
    { "amp", "Clean", "transistor-chorus-120 glass-clean velvet-low-gain full-range-clean even-clean high-headroom-100" },
    { "amp", "Crunch", "london-45 london-50-early london-100 london-bass-100 plate-75 master-lead-50 master-lead-100 anniversary-lead modded-fifty pictorial-80 thick-british-100 monolith-150 touch-express smooth-lead-100 smooth-talker smooth-talker-open live-crunch power-grid slow-burn picked-crunch big-cab-crunch vintage-plus string-clear-crunch straight-drive" },
    { "amp", "High Gain", "saturation-100 twin-rectifier-100 wide-open-100 cascade-two cascade-four small-cascade-combo block-letter-120 block-letter-modern striped-100 three-in-one-lead hot-british-100 destroyer-80 over-the-top-100 rapture-red rapture-blue tight-german-100 full-low-100 aggression-120 four-voice-100 extended-range-50 map-maker granite-feedback fast-attack deep-saturation long-note hard-stop heavy-bottom wall-of-iron wide-gain core-gain dense-mid-gain mix-ready-gain hard-edge-gain levelled-lead build-your-own" },
    { "nam", "NAM", "file.capture" },
    { "ir", "IR", "file.impulse cab.file-loader" },
    { "modulation", "Chorus", "compact-chorus ensemble-chorus paired-chorus still-water-chorus three-line-chorus tone-chorus studio-chorus sweet-chorus split-chorus voices-chorus swarm-taps" },
    { "modulation", "Chorus", "tide-chorus marina-chorus second-self-chorus four-way-chorus skerry-chorus cornflower-chorus undertow-chorus" },
    { "modulation", "Doubler", "take-doubler still-detune delay.doubler" },
    { "modulation", "Flanger", "slate-flanger long-range-flanger glass-flanger battery-flanger studio-flanger dynamic-flanger eleven-moons" },
    { "modulation", "Flanger", "mustard-flanger" },
    { "modulation", "Phaser", "amber-phaser amber-twin-phaser current-phaser two-tower-phaser swing-phaser studio-phaser endless-phaser weather-phaser" },
    { "modulation", "Phaser", "apricot-phaser tangerine-phaser shingle-phaser single-tower-phaser three-speed-phaser clover-phaser walnut-phaser crossed-lamps-phaser" },
    { "modulation", "Uni-Vibe", "lamplight-vibe warp-vibe" },
    { "modulation", "Tremolo", "neon-tremolo valve-bias-tremolo square-tremolo studio-tremolo crossover-tremolo step-tremolo pattern-slicer" },
    { "modulation", "Tremolo", "porchlight-tremolo lighthouse-tremolo" },
    { "modulation", "Tremolo", "bread-knife" },
    { "modulation", "Tremolo", "tradewind-tremolo" },
    { "modulation", "Special", "eleven-shores" },
    { "overdrive", "Overdrive", "drive.topsail" },
    { "distortion", "Distortion", "drive.windlass" },
    { "distortion", "Metal", "drive.firebox" },
    { "delay", "Tape", "saltreel" },
    { "overdrive", "Overdrive", "drive.gorse" },
    // Chase Bliss
    { "delay", "Analog", "crescent-bucket" },
    { "reverb", "All-in-One", "flying-faders" },
    { "overdrive", "Overdrive", "drive.twinstem" },
    { "modulation", "Tremolo", "counterweight-tremolo" },
    // vibes and a chorus from a list of wishes
    { "modulation", "Uni-Vibe", "treadle-swirl firefly-vibe" },
    { "modulation", "Chorus", "goldenrod-chorus" },
    // Walrus Audio
    { "reverb", "All-in-One", "tidal-rooms" },
    { "reverb", "Ambient", "twenty-corners" },
    { "overdrive", "Overdrive", "drive.sextant" },
    { "modulation", "All-in-One", "six-currents" },
    // back with engines of their own: Flashback, Echoplex Preamp, Clarksdale
    { "delay", "All-in-One", "quick-return" },
    { "boost", "Boost", "drive.slipway" },
    { "overdrive", "Overdrive", "drive.ratline" },
    { "modulation", "Panner", "trem-pan follow-panner" },
    { "modulation", "Vibrato", "pitch-vibrato studio-vibrato crooked-wave" },
    { "modulation", "Rotary Speaker", "rotary-tall rotary-short rotary-drum rotary-three rotary-free" },
    { "modulation", "Rotary Speaker", "rotary-stage rotary-four" },
    { "modulation", "Ring Modulator", "carrier-ring tracking-ring ramp-ring frequency-shift pitch.fixed-ring pitch.tuned-clang rust-bell" },
    { "modulation", "Ring Modulator", "walnut-ring bell-machine" },
    { "modulation", "Special", "warble-filter twin-sweep tumble-filter" },
    { "pitch", "Octave", "stair-sub lockstep choir-stack mono-octave low-chord octave-halo low-floor" },
    { "pitch", "Octave", "low-switch" },
    { "pitch", "Whammy", "treadle chord-treadle heel-toe plunge" },
    { "pitch", "Pitch Shifter", "twin-shift chord-glide capo candy-spiral" },
    { "pitch", "Pitch Shifter", "lever-shifter splice-box" },
    { "pitch", "Pitch Shifter", "lower-deck" },
    { "pitch", "Whammy", "wall-bounce" },
    { "pitch", "Harmony", "key-voices scale-pair three-ladders" },
    { "pitch", "Harmony", "four-hands ten-doors" },
    { "pitch", "Freeze", "hold utility.freeze lifted-dampers" },
    { "pitch", "Freeze", "standing-air" },
    { "pitch", "Feedback", "dynamics.feedback-note dynamics.feedback-harmonics" },
    { "instrument", "FM", "synth.six-op" },
    { "instrument", "Analog Mono", "synth.three-osc synth.acid-line synth.patch-panel" },
    { "instrument", "Analog Poly", "synth.five-voice synth.dco-six" },
    { "instrument", "Digital", "synth.wave-scan synth.vector-path synth.attack-and-air synth.partial-bank" },
    { "instrument", "Sampler and Grains", "synth.sample-keys synth.cloud-keys" },
    { "instrument", "Experimental", "synth.west-coast synth.eight-drones synth.breath-and-bore" },
    { "synth", "Synth", "pitch.shaped-lead pitch.trio pitch.triad-drone pitch.quad-drone pitch.nerve pitch.eight-wave pitch.stop-sweep pitch.pulse-strings pitch.gravel-pulse pitch.fever-saw pitch.peak-sweep pitch.floor-shapes pitch.funk-ladder pitch.solo-synth pitch.ensemble-haze pitch.lab-noises pitch.interval-lead pitch.night-operator pitch.deep-pulse pitch.four-paths" },
    { "synth", "Synth", "pitch.nine-tapes" },
    { "simulator", "Guitar and Bass", "filter.guitar-recast filter.acoustic-recast filter.acoustic-mic filter.acoustic-shimmer filter.body-blend filter.bass-recast" },
    { "simulator", "Other Strings", "pitch.twelve pitch.sitar pitch.court-strings" },
    { "delay", "Analog", "dusk longbucket swellbucket nightbucket murk arpeggio" },
    { "delay", "Tape", "orbit quadloop slide valveslide reel amber felt swelltape sweep ferric hotreel twelveway head-rail" },
    { "delay", "Drum", "drum oilcan quartet" },
    { "delay", "Digital", "clear driftduck rack83 courtesy converter twin volley backhand tilt swelldigital preamprack" },
    { "delay", "Modulated", "ripple chorale phase bubble" },
    { "delay", "Reverse", "rewind reverie gyre backroom turned-solo" },
    { "delay", "Pitch", "halo stair harmony frost spiral-echo" },
    { "delay", "Multi-Tap", "taps prism cascade sixtyfour" },
    { "delay", "Rhythm", "euclid lattice tiles catch fourshot shards" },
    { "delay", "Ambient", "aura corona held room runaway expanse warmhall" },
    { "delay", "Lo-Fi", "crumble fuzztide" },
    { "delay", "All-in-One", "echo-house" },
    { "delay", "Analog", "six-chains rose-bucket eight-buckets walnut-bucket elastic-bucket" },
    { "delay", "Tape", "button-loop" },
    { "delay", "Digital", "swept-clock eight-modes" },
    { "delay", "All-in-One", "sixteen-ways smeared-repeats ten-dials two-engines" },
    { "reverb", "Hall", "open-hall mellow-hall swirl-hall motion-hall big-space long-space two-spaces era-rack tomorrow-hall" },
    { "reverb", "Room", "warm-room motion-room small-space off-mic near-air echo-chamber stairwell tiled-bath deep-room" },
    { "reverb", "Plate", "bright-sheet motion-plate studio-plate quick-sheet sheet-metal" },
    { "reverb", "Spring", "combo-spring brown-tank boxed-springs loose-coil drip-tank twin-loop" },
    { "reverb", "Shimmer", "twin-voice halo overtone octave-haze interval-tank octave-sky" },
    { "reverb", "Ambient", "slow-bloom glint-bloom orbit-hall sky-wash grain-pad deep-cavern repeat-haze scatter-cave cumulus vast-nave night-drift event-horizon star-field umbra air-organ four-climates worn-and-whole held-breath resonant-drift held-air" },
    { "reverb", "Gated", "shaped-tail gated-burst" },
    { "reverb", "Reverse", "twin-reversal back-bloom vanish two-skies long-return flip-anchor" },
    { "reverb", "Lo-Fi", "velvet-blur noise-wall cracked-spring cold-clock" },
    { "reverb", "All-in-One", "clear-eight rack-eight six-chambers" },
    { "reverb", "Hall", "slider-hall wandering-hall matrix-chamber" },
    { "reverb", "Plate", "hung-steel" },
    { "reverb", "All-in-One", "one-knob lever-room preset-ninety ninety-nine four-in-a-row pocket-hall swaying-hall dozen-spaces clear-evening" },
    { "delay", "All-in-One", "clock-tower" },
    // five compact pedals
    { "modulation", "Chorus", "clearwater-chorus" },
    { "modulation", "Flanger", "lilac-flanger" },
    { "modulation", "Phaser", "juniper-phaser" },
    { "pitch", "Octave", "umber-octave" },
    { "delay", "Digital", "chalk-line" },
    { "reverb", "All-in-One", "weather-map" },
    // Hall of Fame, M300, Wet, Dispatch Master, Echorec for the pedalboard
    { "reverb", "All-in-One", "grand-foyer six-lamps" },
    { "reverb", "Ambient", "still-lake" },
    { "delay", "Ambient", "far-call" },
    { "delay", "Drum", "gilt-heads" },
    { "texture", "Tape", "rental-tape twin-decks little-four-track seasick-echo modulation.tape-colour modulation.chewed-tape" },
    { "texture", "Vinyl", "dusty-groove squeezed-cylinder warped-side parlor-horn" },
    { "texture", "Wobble", "restless-shoal" },
    { "texture", "Digital Artifacts", "thin-stream" },
    { "texture", "All-in-One", "curiosity-cabinet lost-property" },
    { "grain", "Granular", "swarm crossstitch touchsampler delay.swarm delay.graindrift delay.twingrains" },
    { "grain", "Micro-Looper", "sharedclock wornlayers longmemory" },
    { "grain", "Tape Speed", "threeheads handtape" },
    { "grain", "Glitch", "eightglitches shortcatch" },
    { "vocal", "Clean-Up", "mic-stage pop-guard breath-gate de-esser leveller howl-guard" },
    { "vocal", "Tone", "strip voice-eq exciter small-speaker" },
    { "vocal", "Tuning", "tune register" },
    { "vocal", "Harmony", "harmony choir doubler" },
    { "vocal", "Special", "vocoder robot whisper" },
    { "volume", "Volume", "utility.gain utility.volume" },
    { "volume", "Swell", "dynamics.slow-bow dynamics.auto-swell dynamics.bow-in" },
    { "utility", "Stereo", "pan width imager" },
    { "utility", "Routing", "align touch-split" },
    { "utility", "Performance", "pedal-voice laser shuffle-loop" } };

int categoryAt (const std::string& id)
{
    const auto& all = categories(); for (size_t i = 0; i < all.size(); ++i) if (id == all[i].id) return (int) i;
    return (int) all.size() - 1;
}

// Cabinets say in their id what they are.
Kind cabinet (const std::string& name)
{
    const auto has = [&] (const char* s) { return name.find (s) != std::string::npos; }; const int c = categoryAt ("cab");
    if (name.starts_with ("mic-")) return { categoryAt ("mic"), 1, "Microphone" };
    const int bass = categoryAt ("bass-cab"); if (name.starts_with ("voice-")) return { bass, 6, "Artist Sets" }; if (name == "matched") return { c, 7, "By the Amp" };
    if (has ("-b1")) return { bass, 1, "1 Speaker" }; if (has ("-b2")) return { bass, 2, "2 Speakers" }; if (has ("-b4")) return { bass, 3, "4x10" }; if (has ("-b6") || has ("-b8")) return { bass, 4, "6x10 and 8x10" };
    if (has ("-412") || has ("-812")) return { c, 4, "4x12" };
    if (has ("-410")) return { c, 3, "4x10" };
    if (has ("-212")) return { c, 2, "2x12" };
    return { c, 1, "1 Speaker" };
}
} // namespace

const std::vector<ShelfInfo>& shelves()
{
    static const std::vector<ShelfInfo> list {
        { "Guitar", "Boost, Drive, Fuzz, Compressor, EQ, Wah", "overdrive" }, { "Bass", "Compressor, EQ, Drive, Fuzz, Octave", "compressor" }, { "Guitar Amp", "Amp, Preamp, Cabinet, NAM, IR", "amp" }, { "Bass Amp", "Amp, Cabinet", "cab" },
        { "Instruments", "Synths and samplers for the keys", "instrument" }, { "Modulation", "Chorus, Phaser, Tremolo, Rotary", "modulation" }, { "Spatial System", "Delay, Reverb", "reverb" }, { "Pitch", "Octave, Whammy, Harmony, Synth", "pitch" },
        { "Studio Instruments", "Preamp, Compressor, EQ, Mic, Vocal", "mic" }, { "Experimental", "Lo-Fi, Granular", "grain" }, { "Utility", "Volume, Stereo, Routing", "utility" } };
    return list;
}
const std::vector<Category>& categories()
{
    static const std::vector<Category> list {
        { "boost", "Boost", forGuitar }, { "overdrive", "Overdrive", forGuitar }, { "distortion", "Distortion", forGuitar }, { "fuzz", "Fuzz", forGuitar }, { "compressor", "Compressor", forGuitar }, { "gate", "Noise Gate", forGuitar }, { "eq", "EQ", forGuitar },
        { "wah", "Wah", forGuitar }, { "filter", "Filter", forGuitar }, { "simulator", "Simulator", forGuitar },
        { "bass-compressor", "Bass Compressor", forTheBass, "compressor" }, { "bass-eq", "Bass EQ", forTheBass, "eq" }, { "bass-filter", "Bass Wah and Filter", forTheBass, "wah" }, { "bass-drive", "Bass Drive", forTheBass, "overdrive" }, { "bass-fuzz", "Bass Fuzz", forTheBass, "fuzz" },
        { "bass-modulation", "Bass Chorus and Flanger", forTheBass, "modulation" }, { "bass-pitch", "Bass Octave and Synth", forTheBass, "pitch" },
        { "amp", "Amp", guitarAmps }, { "guitar-preamp", "Preamp", guitarAmps, "amp" }, { "cab", "Cabinet", guitarAmps }, { "nam", "NAM", guitarAmps }, { "ir", "IR", guitarAmps },
        { "bass-amp", "Bass Amp", bassAmps, "amp" }, { "bass-cab", "Bass Cabinet", bassAmps, "cab" },
        { "instrument", "Instrument", instruments }, { "modulation", "Modulation", modulations }, { "delay", "Delay", spatial }, { "reverb", "Reverb", spatial }, { "pitch", "Pitch", pitches }, { "synth", "Synth", pitches },
        { "studio-preamp", "Studio Preamp", studio, "amp" }, { "studio-compressor", "Studio Compressor", studio, "compressor" }, { "studio-eq", "Studio EQ", studio, "eq" }, { "mic", "Microphone", studio }, { "vocal", "Vocal", studio },
        { "texture", "Lo-Fi", experimental }, { "grain", "Granular", experimental }, { "volume", "Volume", utilities }, { "utility", "Utility", utilities } };
    return list;
}

// What most people reach for, first things first. Shown on top of each category.
int popularity (const std::string& id)
{
    static const std::map<std::string, int> rank = []
    {
        const char* const list = "dynamics.ota-squash dynamics.fet-limiter dynamics.optical-leveler dynamics.vca-sustain dynamics.ota-blend dynamics.decay-keeper dynamics.slow-bow "
            "drive.moss drive.amber drive.cedar drive.flint drive.slate drive.linen drive.juniper-pair drive.larch drive.glacier drive.copper drive.bluebell "
            "fuzz.heather fuzz.clay fuzz.geyser fuzz.scree fuzz.kestrel fuzz.arc "
            "fuzz.tempest fuzz.bellows fuzz.flock fuzz.tundra "
            "amp.black-combo-85 amp.black-combo-22 amp.chapel-thirty "
            "amp.two-cone-120 "
            "amp.twin-lead-100 amp.quad-lead-100 amp.nineties-lead-100 amp.london-lead amp.london-breaker-45 amp.london-eighteen amp.split-lead "
            "amp.triple-lead-100 amp.rack-four amp.two-range-100 amp.hybrid-100 amp.london-200 "
            "amp.road-combo-40 amp.two-ten-40 amp.cold-steel-100 "
            "amp.show-head-85 "
            "amp.still-house amp.two-boosts amp.six-curves amp.harvest-bass "
            "amp.red-brick "
            "amp.black-panel-85 amp.black-panel-22 amp.top-boost-30 amp.london-100 amp.master-lead-100 amp.touch-express amp.saturation-100 amp.twin-rectifier-100 amp.block-letter-120 amp.block-letter-two amp.stadium-300 "
            "cab.stage-212k cab.chapel-212 cab.weave-412m cab.modern-412v cab.delta-112k cab.flag-b810 cab.mic-m57 cab.mic-r121 "
            "filter.eq-graphic10 filter.eq-param6 filter.eq-gyrator10 filter.eq-tilt filter.wah-cube filter.wah-bright filter.env-opto filter.env-ladder filter.tube-talk "
            "modulation.compact-chorus modulation.still-water-chorus modulation.amber-phaser modulation.lamplight-vibe modulation.glass-flanger modulation.square-tremolo modulation.rotary-tall modulation.swarm-taps "
            "pitch.treadle pitch.choir-stack pitch.stair-sub pitch.night-operator pitch.three-ladders pitch.candy-spiral pitch.key-voices pitch.lifted-dampers "
            "delay.orbit delay.dusk delay.longbucket delay.slide delay.ferric delay.nightbucket delay.quartet delay.preamprack delay.cascade delay.echo-house "
            "reverb.era-rack reverb.star-field reverb.cumulus reverb.octave-sky reverb.vast-nave reverb.scatter-cave reverb.event-horizon reverb.umbra reverb.air-organ reverb.brown-tank "
            "reverb.weather-map delay.clock-tower "
            "modulation.twelve-winds modulation.tide-and-tank drive.two-suns drive.four-weirs amp.three-and-room "
            "reverb.grand-foyer delay.far-call reverb.six-lamps delay.drum delay.gilt-heads reverb.still-lake "
            "delay.quick-return drive.slipway "
            "delay.sixteen-ways reverb.hung-steel reverb.slider-hall reverb.wandering-hall reverb.one-knob reverb.dozen-spaces delay.button-loop "
            "texture.rental-tape texture.thin-stream texture.twin-decks texture.restless-shoal texture.squeezed-cylinder grain.swarm grain.sharedclock grain.wornlayers grain.handtape delay.swarm "
            "vocal.strip vocal.tune vocal.harmony vocal.de-esser vocal.doubler vocal.vocoder utility.gain utility.volume utility.pan";
        std::map<std::string, int> m; int n = 0; std::istringstream words (list); std::string w; while (words >> w) m[w] = ++n; return m;
    }();
    const auto i = rank.find (id); return i != rank.end() ? i->second : 0;
}

Kind kindOf (const std::string& id)
{
    static const std::map<std::string, Kind> known = []
    {
        std::map<std::string, Kind> m; int order = 0;
        for (const auto& r : rows)
        {
            ++order; std::istringstream words (r.ids); std::string w; int at = order;
            for (const auto& [id, k] : m) if (k.category == categoryAt (r.category) && std::string (k.name) == r.kind) at = std::min (at, k.order);      // a kind may go on in another row
            while (words >> w) m[w.find ('.') == std::string::npos ? std::string (r.category) + "." + w : w] = { categoryAt (r.category), at, r.kind };
        }
        return m;
    }();
    if (const auto i = known.find (id); i != known.end()) return i->second;
    const auto dot = id.find ('.'); const auto family = id.substr (0, dot);
    if (family == "cab" && dot != std::string::npos) return cabinet (id.substr (dot + 1));
    return { categoryAt (family == "drive" ? "overdrive" : family == "dynamics" ? "compressor" : family), 900, "More" };
}

// Parts of a device that is one block now. They open and sound in the rigs that have them, but no list offers them. One line for each.
std::string replacedBy (const std::string& id)
{
    static const std::map<std::string, std::string> whole {
        { "amp.rapture-blue", "amp.rapture-three" },
        { "amp.rapture-red", "amp.rapture-three" },
        { "amp.thick-british-100", "amp.thick-british-two" },
        { "amp.cascade-four", "amp.cascade-four-three" },
        { "filter.eq-coil5", "amp.cascade-four-three" },
        { "amp.striped-100", "amp.striped-three" },
        { "amp.black-panel-22", "amp.black-combo-22" },
        { "amp.black-panel-85", "amp.black-combo-85" },
        { "amp.pentode-30", "amp.chapel-thirty" },
        { "amp.top-boost-30", "amp.chapel-thirty" },
        { "amp.pentode-15", "amp.chapel-fifteen" },
        { "amp.london-100", "amp.london-lead" },
        { "amp.transistor-chorus-120", "amp.two-cone-120" },
        { "drive.needle", "drive.plumbline" },
        { "dynamics.tight-gate", "drive.plumbline" },
        { "drive.monsoon", "drive.cathedral" },
        { "drive.drizzle", "drive.cathedral" },
        { "drive.cliff", "drive.escarpment" },
        { "drive.foundry", "drive.reliquary" },
        { "filter.wah-wide", "filter.treadle-trio" },
        { "filter.lfo-pulse", "filter.switchyard" },
        { "reverb.cumulus", "reverb.weather-map" },
        { "delay.frost", "delay.clock-tower" },
    };
    const auto i = whole.find (id); return i == whole.end() ? std::string() : i->second;
}

// The cabinet an amp is known with; where there is none, one that suits its kind.
std::string cabinetFor (const std::string& amp)
{
    static const std::map<std::string, std::string> known = []
    {
        struct Pair { const char* cab; const char* amps; };
        static const Pair pairs[] {
            { "tweed-108", "pocket-tweed" },
            { "tweed-112", "wide-tweed high-pass-tweed pentode-tweed-15" },
            { "tweed-410", "four-ten-tweed" },
            { "delta-112k", "black-panel-22 two-era-20" },
            { "stage-212k", "black-panel-85 glass-clean full-range-clean even-clean velvet-low-gain" },
            { "broad-410", "black-panel-40" },
            { "stage-212n", "black-panel-pro" },
            { "studio-110", "black-panel-12" },
            { "dome-b215", "silver-panel-bass silver-panel-100" },
            { "pacific-b410", "panel-bass-300" },
            { "weave-412m", "london-45 london-100 hot-british-100 vintage-plus power-grid live-crunch" },
            { "weave-412e", "london-50-early" },
            { "weave-412h", "london-bass-100" },
            { "modern-412t", "master-lead-100 master-lead-50" },
            { "modern-412v", "anniversary-lead modded-fifty block-letter-120 block-letter-modern striped-100 three-in-one-lead full-low-100 aggression-120 extended-range-50 granite-feedback" },
            { "plate-412", "plate-75" },
            { "chapel-112", "pentode-15 compact-british-25" },
            { "chapel-212", "pentode-30 top-boost-30 chime-open" },
            { "chapel-212g", "top-boost-modern" },
            { "head-412", "high-headroom-100" },
            { "mixed-212", "class-a-30 open-loop-30" },
            { "slab-412", "pictorial-80 thick-british-100" },
            { "amber-b115", "small-terror-500" },
            { "amber-b810", "valve-200" },
            { "cream-112", "touch-express smooth-talker smooth-talker-open" },
            { "doom-412", "monolith-150 slow-burn" },
            { "sol-b112", "graphic-300" },
            { "even-412", "saturation-100" },
            { "deep-412", "twin-rectifier-100" },
            { "compact-112", "wide-open-100 cascade-two small-cascade-combo" },
            { "coast-112", "cascade-four" },
            { "lead-112", "destroyer-80" },
            { "cross-412", "over-the-top-100 rapture-red rapture-blue" },
            { "cross-412", "rapture-three" }, { "slab-412", "thick-british-two" }, { "coast-112", "cascade-four-three" }, { "deep-412", "three-lane-100" },
            { "modern-412t", "twin-lead-100 nineties-lead-100 split-lead" }, { "modern-412v", "quad-lead-100" }, { "weave-412m", "london-lead" }, { "chapel-212g", "london-breaker-45" }, { "cream-112", "london-eighteen" },
            { "modern-412t", "triple-lead-100 rack-four hybrid-100" }, { "weave-412m", "two-range-100" }, { "weave-412h", "london-200" },
            { "modern-412v", "striped-three" }, { "delta-112k", "black-combo-22" }, { "stage-212k", "black-combo-85" }, { "chapel-212", "chapel-thirty" }, { "chapel-112", "chapel-fifteen" },
            { "flag-b810", "stadium-300 stadium-classic stadium-anniversary" },
            { "flip-b115", "flip-top-30" },
            { "flag-b410", "touring-1200" },
            { "power-b410", "twelve-pack-bass brick-tube-750 carbine-900" },
            { "oval-609", "single-six-10" },
            { "catalogue-212", "catalogue-60" },
            { "swing-112", "charlie-18" },
            { "solid-212", "transistor-chorus-120" },
            { "solid-212", "two-cone-120" },
            { "dome-b215", "show-head-85" },
            { "delta-112k", "road-combo-40" }, { "modern-412v", "block-letter-two" }, { "modern-412t", "cold-steel-100" }, { "solid-212", "two-ten-40" },
            { "hall-b410", "studio-hybrid-400 studio-hybrid-900" },
            { "tall-412", "tight-german-100" },
            { "cast-112", "smooth-lead-100" },
            { "ranch-112", "modern-tweed-15" },
            { "tuned-212", "pentode-sixty-six" },
            { "junior-112", "twin-voice-15" },
            { "tight-412", "four-voice-100" },
            { "map-412g", "map-maker" },
            { "fold-b118", "blue-line-360" },
            { "yellow-b410", "little-four-band" },
            { "nord-b410", "definition-650" } };
        std::map<std::string, std::string> m; for (const auto& p : pairs) { std::istringstream words (p.amps); std::string w; while (words >> w) m["amp." + w] = std::string ("cab.") + p.cab; }
        return m;
    }();
    if (amp.rfind ("amp.", 0) != 0) return {};
    if (amp == "amp.three-and-room") return {};      // it carries its own
    if (const auto i = known.find (amp); i != known.end()) return i->second;
    const auto kind = kindOf (amp).name; if (categories()[(size_t) kindOf (amp).category].group == studio) return {};
    return kind == "Preamp" ? "" : forBass (amp) ? "cab.plain-b410" : kind == "British Class A" ? "cab.chapel-212" : kind == "High Gain" ? "cab.modern-412v" : kind == "Crunch" ? "cab.weave-412m" : "cab.stage-212k";
}

std::string signOfKind (const std::string& id) { const auto& c = categories()[(size_t) kindOf (id).category]; return c.like != nullptr ? c.like : c.id; }
bool forBass (const std::string& id) { const int g = categories()[(size_t) kindOf (id).category].group; return g == forTheBass || g == bassAmps; }
int hueOf (const std::string& id) { return hueOfCategory (signOfKind (id)); }
int hueOfCategory (const std::string& c)
{
    // ember, coral, rose, lilac, violet, ink, sky, teal, lime, sun, dusk, steel: the numbers of light::Hue
    enum { ember, coral, rose, lilac, violet, ink, sky, teal, lime, sun, dusk, steel };
    if (c == "boost" || c == "overdrive" || c == "distortion" || c == "fuzz") return ember; if (c == "amp" || c == "cab" || c == "mic" || c == "nam" || c == "ir") return sun; if (c == "eq" || c == "wah" || c == "filter") return lime;
    if (c == "modulation") return lilac; if (c == "pitch" || c == "synth" || c == "simulator" || c == "instrument") return rose; if (c == "delay") return sky; if (c == "reverb") return violet; if (c == "vocal") return ink; if (c == "texture" || c == "grain") return dusk; return steel;
}

CardPicture pictureOf (const std::string& id)
{
    const auto k = kindOf (id); const std::string c = signOfKind (id);
    return c == "cab" ? CardPicture::microphones : c != "eq" ? CardPicture::scale : k.name == "Graphic" ? CardPicture::faders : CardPicture::points;
}
