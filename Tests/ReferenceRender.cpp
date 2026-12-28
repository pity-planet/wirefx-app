// Keeps a sound that was approved. "save" renders presets with a fixed guitar in every scene and
// through changes of scene, and writes the preset beside the sound. "compare" loads those saved
// presets, not the ones of today, plays them with the engine of today and says how far it is off.
//
//   ReferenceRender save <folder> <group or name>...
//   ReferenceRender compare <folder>          fails when a take differs by more than -60 dB of its own level; through changes of scene by more than -18 dB
#define main starterRigsMain
// The string is as loud as it was when the sounds were approved: louder than the presets are measured with.
#include "StarterRigsTest.cpp"
#undef main
#include <filesystem>
#include <fstream>

namespace
{
using Stereo = std::array<std::vector<float>, 2>;
// scene 0..2; 3: begins in the first one and goes on to the others while the strings ring
Stereo take (const Registry& registry, const RigState& rig, int scene, const std::vector<float>& x)
{
    Engine e (registry); GlobalSettings g; g.limiter = false; e.setGlobals (g); e.prepare (kRate, kBlock); e.load (rig); if (scene < 3) e.recallScene (scene);
    const size_t before = (size_t) (0.4 * kRate) / kBlock * kBlock, total = before + x.size() / kBlock * kBlock; Stereo out; for (auto& o : out) o.assign (total, 0.0f);
    std::vector<float> none (kBlock, 0.0f), play (kBlock), send (kBlock);
    for (size_t at = 0; at < total; at += kBlock)
    {
        if (scene == 3) { const double t = ((double) at - (double) before) / kRate; if (std::abs (t - 2.0) < 0.5 * kBlock / kRate) e.recallScene (1); if (std::abs (t - 3.2) < 0.5 * kBlock / kRate) e.recallScene (2); }
        for (size_t i = 0; i < (size_t) kBlock; ++i) play[i] = at >= before ? x[at - before + i] : 0.0f;
        const float* ins[] { play.data(), play.data(), none.data(), none.data(), none.data(), none.data() }; float* outs[] { &out[0][at], &out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; e.process (io); if (at % (kBlock * 40) == 0) e.collectGarbage();
    }
    return out;
}
void put (std::ofstream& f, uint32_t v, int n) { for (int i = 0; i < n; ++i) f.put ((char) (v >> (8 * i) & 255)); }
void writeWav (const std::filesystem::path& p, const Stereo& s)      // 32-bit float: heard and compared from the same file
{
    std::ofstream f (p, std::ios::binary); const auto bytes = (uint32_t) (s[0].size() * 8); f << "RIFF"; put (f, 36 + bytes, 4); f << "WAVEfmt "; put (f, 16, 4); put (f, 3, 2); put (f, 2, 2); put (f, (uint32_t) kRate, 4); put (f, (uint32_t) kRate * 8, 4); put (f, 8, 2); put (f, 32, 2); f << "data"; put (f, bytes, 4);
    std::vector<float> both (s[0].size() * 2); for (size_t i = 0; i < s[0].size(); ++i) { both[2 * i] = s[0][i]; both[2 * i + 1] = s[1][i]; } f.write ((const char*) both.data(), bytes);
}
Stereo readWav (const std::filesystem::path& p)
{
    std::ifstream f (p, std::ios::binary); std::vector<char> all ((std::istreambuf_iterator<char> (f)), {}); Stereo s; if (all.size() < 44) return s; const size_t n = (all.size() - 44) / 8; const auto* x = (const float*) (all.data() + 44); for (auto& c : s) c.resize (n);
    for (size_t i = 0; i < n; ++i) { s[0][i] = x[2 * i]; s[1][i] = x[2 * i + 1]; } return s;
}
double rms (const Stereo& s, const Stereo* minus = nullptr) { double sum = 0; for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < s[c].size(); ++i) { const double v = s[c][i] - (minus != nullptr ? (*minus)[c][i] : 0.0f); sum += v * v; } return std::sqrt (sum / (double) std::max<size_t> (1, 2 * s[0].size())); }
const char* const kTakes[] { "scene1", "scene2", "scene3", "changes" };
}

int main (int argc, char** argv)
{
    if (argc < 3) return 2; const std::string mode = argv[1]; const std::filesystem::path folder = argv[2]; Registry registry; registerAll (registry); const auto x = guitar (-18.0); int off = 0, done = 0;
    std::vector<std::pair<std::string, RigState>> rigs;
    if (mode == "save")
    {
        std::filesystem::create_directories (folder);
        for (auto& r : starterRigs (registry)) for (int i = 3; i < argc; ++i) if (r.group == argv[i] || r.name == argv[i]) { r.rig.name = r.name; rigs.push_back ({ r.name, r.rig }); std::ofstream (folder / (r.name + ".mrig"), std::ios::binary) << toJson (r.rig); break; }
    }
    else for (const auto& f : std::filesystem::directory_iterator (folder)) if (f.path().extension() == ".mrig") { std::ifstream in (f.path(), std::ios::binary); std::string text ((std::istreambuf_iterator<char> (in)), {}), why; if (auto r = rigFromJson (text, why)) rigs.push_back ({ f.path().stem().string(), *r }); else { std::printf ("FAIL  %s does not open: %s\n", f.path().stem().string().c_str(), why.c_str()); ++off; } }
    struct Job { size_t rig; int take; std::string line; bool bad = false; }; std::vector<Job> jobs; for (size_t i = 0; i < rigs.size(); ++i) for (int t = 0; t < 4; ++t) jobs.push_back ({ i, t, {} }); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::min (8u, std::max (1u, std::thread::hardware_concurrency() / 2)); ++k) crew.emplace_back ([&]
    {
        for (size_t j; (j = next++) < jobs.size();)
        {
            auto& job = jobs[j]; const auto& [name, rig] = rigs[job.rig]; const auto now = take (registry, rig, job.take, x); const auto file = folder / (name + " - " + kTakes[job.take] + ".wav"); char line[200];
            if (mode == "save") { writeWav (file, now); std::snprintf (line, sizeof line, "%-28s %-8s %6.1f dBFS rms", name.c_str(), kTakes[job.take], 20 * std::log10 (rms (now) + 1e-12)); }
            else { const auto was = readWav (file); const bool same = was[0].size() == now[0].size(); const double level = 20 * std::log10 (rms (was) + 1e-12), diff = same ? 20 * std::log10 (rms (now, &was) + 1e-12) - level : 99.0; job.bad = diff > (job.take == 3 ? -18.0 : -60.0);      /* on the way from scene to scene only what sounds within the scenes was approved: how they change has been made better since */  std::snprintf (line, sizeof line, "%s  %-28s %-8s difference %6.1f dB", job.bad ? "FAIL" : "ok  ", name.c_str(), kTakes[job.take], diff); }
            job.line = line;
        }
    });
    for (auto& t : crew) t.join(); for (const auto& j : jobs) { std::printf ("%s\n", j.line.c_str()); off += j.bad; ++done; }
    std::printf ("%d takes, %d off\n", done, off); return off != 0;
}
