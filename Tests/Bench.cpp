// Measures every registered effect and writes the results as JSON.
//
//   Bench                              everything
//   Bench --family drive,fuzz          some families
//   Bench --id drive.moss,delay.*      some effects, * stands for any text
//   Bench --list                       what there is
//
// The summary on the screen lists only what needs attention. FAIL breaks a rule
// of the contract; "look" may be intended, and a person has to decide.
// Exit code: 0 all well, 1 something failed, 2 wrong use, 3 an effect crashed.
#include "../Source/dsp/Catalog.h"
#include "bench/AllocationHooks.h"
#include "bench/Measure.h"
#include "bench/TestFiles.h"

#include <atomic>
#include <condition_variable>
#include <csignal>
#include <set>
#include <thread>

#include <nlohmann/json.hpp>

using namespace mr;
using namespace mr::bench;
using Json = nlohmann::ordered_json;

namespace
{
struct Options
{
    std::vector<std::string> ids, families;
    std::string out = "bench.json";
    int jobs = 0;
    bool list = false, compareAll = false, similarity = true;
};

const char* const kHelp =
    "Bench [--family NAME,...] [--id PATTERN,...] [--out FILE] [--jobs N]\n"
    "      [--compare-all] [--no-similarity] [--list]\n"
    "\n"
    "  --family       effects whose id starts with one of these names\n"
    "  --id           effects by id; * stands for any text\n"
    "  --out          the JSON file, bench.json unless given\n"
    "  --jobs         effects measured at the same time, one per core unless given\n"
    "  --compare-all  look for near-duplicates among all effects, not only the chosen ones\n";

std::vector<std::string> split (const std::string& s)
{
    std::vector<std::string> out;
    for (size_t at = 0; at <= s.size();)
    {
        const size_t comma = std::min (s.find (',', at), s.size());
        if (comma > at) out.push_back (s.substr (at, comma - at));
        at = comma + 1;
    }
    return out;
}

bool matches (const char* pattern, const char* s)
{
    if (*pattern == '*') return matches (pattern + 1, s) || (*s != 0 && matches (pattern, s + 1));
    if (*pattern == 0 || *s == 0) return *pattern == *s;
    return *pattern == *s && matches (pattern + 1, s + 1);
}

std::string familyOf (const EffectInfo& info) { return info.id.substr (0, info.id.find ('.')); }

bool chosen (const Options& o, const EffectInfo& info)
{
    if (! o.families.empty() && std::find (o.families.begin(), o.families.end(), familyOf (info)) == o.families.end()) return false;
    return o.ids.empty() || std::any_of (o.ids.begin(), o.ids.end(), [&] (const auto& p) { return matches (p.c_str(), info.id.c_str()); });
}

// process() is noexcept, so whatever goes wrong in it ends the program. Say where.
void crashed (const char* why)
{
    std::fprintf (stderr, "\nThe bench was ended by %s while measuring %s (%s).\n", why, Now::effect != nullptr ? Now::effect : "nothing", Now::step);
    std::fflush (stderr);
    std::_Exit (3);
}
void onSignal (int s) { crashed (s == SIGSEGV ? "a memory error" : (s == SIGILL ? "an illegal instruction" : (s == SIGFPE ? "an arithmetic error" : "abort()"))); }
void catchCrashes()
{
    for (int s : { SIGSEGV, SIGILL, SIGFPE, SIGABRT }) std::signal (s, onSignal); // per thread on Windows
    std::set_terminate ([] { crashed ("an exception where none is allowed"); });
}

// Calls fn (i) for i below n on several threads and says now and then what is going on.
template <typename Fn>
void parallel (int n, int jobs, const std::vector<Report>& reports, const char* what, Fn&& fn)
{
    std::atomic<int> next { 0 }, done { 0 };
    jobs = std::clamp (jobs, 1, std::max (n, 1));
    std::vector<std::atomic<int>> busy ((size_t) jobs);
    for (auto& b : busy) b = -1;
    std::mutex mutex; std::condition_variable finished;
    std::vector<std::thread> threads;
    for (int t = 0; t < jobs; ++t) threads.emplace_back ([&, t]
    {
        catchCrashes();
        for (int i; (i = next++) < n;) { busy[(size_t) t] = i; fn (i); busy[(size_t) t] = -1; ++done; }
        const std::lock_guard<std::mutex> lock (mutex);
        finished.notify_all();
    });
    {
        std::unique_lock<std::mutex> lock (mutex);
        while (! finished.wait_for (lock, std::chrono::seconds (10), [&] { return done == n; }))
        {
            std::string names;
            for (auto& b : busy) if (const int i = b; i >= 0 && i < (int) reports.size()) names += " " + reports[(size_t) i].def->info.id;
            std::fprintf (stderr, "%s: %d of %d%s%s\n", what, done.load(), n, names.empty() ? "" : ", busy with", names.c_str());
        }
    }
    for (auto& t : threads) t.join();
}

// --- JSON ---------------------------------------------------------------------------
Json num (double x, int digits = 2)
{
    if (! std::isfinite (x)) return nullptr;
    const double scale = std::pow (10.0, digits);
    return std::round (x * scale) / scale;
}
Json nums (const std::vector<double>& v, int digits = 2) { Json a = Json::array(); for (double x : v) a.push_back (num (x, digits)); return a; }

Json toJson (const Report& r)
{
    const EffectInfo& info = r.def->info;
    static constexpr const char* methods[] { "circuit", "behavioural", "utility" };
    Json j;
    j["id"] = info.id; j["name"] = info.name; j["family"] = familyOf (info); j["category"] = info.category; j["method"] = methods[(int) info.method];
    j["result"] = r.failed() ? "fail" : (r.problems.empty() ? "pass" : "look");
    Json problems = Json::array();
    for (const auto& p : r.problems) problems.push_back ({ { "severity", p.fail ? "fail" : "look" }, { "check", p.check }, { "text", p.text } });
    j["problems"] = problems;
    if (! r.resourceKind.empty()) j["testFile"] = r.resourceKind;

    const auto& st = r.stability;
    Json faults = Json::array();
    for (const auto& c : st.faults)
        faults.push_back ({ { "signal", c.signal }, { "sampleRate", c.fs }, { "block", c.block }, { "notFinite", c.health.nonFinite }, { "subnormal", c.health.subnormal }, { "peakDb", num (dsp::gainToDb (c.health.peak)) } });
    j["stability"] = { { "runs", st.cases }, { "faults", faults }, { "peakDb", num (dsp::gainToDb (st.loudest.health.peak)) },
                       { "peakAt", text ("%s, %.1f kHz, block %d", st.loudest.signal.c_str(), st.loudest.fs / 1000.0, st.loudest.block) },
                       { "allocations", st.allocations }, { "staysSubnormal", st.subnormalTail }, { "blockSizeDifferenceDb", num (st.blockSizeDb) },
                       { "repeatDifferenceDb", num (st.repeatDb) }, { "silenceAfterResetDb", num (st.afterResetDb) } };

    j["response"] = { { "inputDb", -60 }, { "hz", nums (r.response.hz, 1) }, { "gainDb", nums (r.response.gainLeft) } };
    if (nums (r.response.gainRight) != nums (r.response.gainLeft)) j["response"]["gainRightDb"] = nums (r.response.gainRight);
    j["response"]["bandGainDb"] = nums (r.response.band);

    Json harmonics = Json::array();
    for (const auto& h : r.harmonics)
    {
        Json e { { "inputDb", h.inputDb }, { "fundamentalDb", num (h.levelDb[0]) } };
        if (h.hasFundamental)
        {
            e["thdPercent"] = num (h.thdPercent, 4);
            e["harmonicsDb"] = nums (std::vector<double> (h.levelDb.begin() + 1, h.levelDb.end()), 1);
            e["aliasDb"] = num (h.aliasDb, 1); e["otherDb"] = num (h.restDb, 1);
        }
        e["dc"] = num (h.dc, 6);
        harmonics.push_back (e);
    }
    j["harmonics"] = { { "hz", num (683.0 * 48000.0 / 32768.0) }, { "levels", harmonics } };
    j["noise"] = { { "rmsDb", num (r.idle.rmsDb) }, { "peakDb", num (r.idle.peakDb) }, { "dc", num (r.idle.dc, 6) } };

    Json latency = Json::array();
    for (const auto& l : r.latency)
        latency.push_back ({ { "sampleRate", l.fs }, { "reported", l.reported }, { "measured", l.measured < 0.0 ? Json (nullptr) : Json (l.measured) }, { "method", l.correlated ? "correlation" : "onset" }, { "atOtherSettings", l.otherSettings } });
    j["latency"] = latency;
    j["tail"] = { { "reportedSeconds", num (r.tail.reported, 3) }, { "measuredSeconds", num (r.tail.measured, 3) }, { "stillRinging", r.tail.stillRinging } };

    Json params = Json::array();
    for (const auto& p : r.params)
    {
        Json e { { "id", p.id }, { "audible", p.audible }, { "changeDb", num (p.changeDb) }, { "at", num (p.at, 4) } };
        if (p.waveOnly) e["waveformOnly"] = true;
        if (p.needsOthers) e["onlyWithOtherSettings"] = true;
        if (! p.sameChoices.empty()) { Json a = Json::array(); for (const auto& [x, y] : p.sameChoices) a.push_back ({ x, y }); e["sameChoices"] = a; }
        params.push_back (e);
    }
    j["parameters"] = params;
    j["level"] = { { "againstBypassDb", num (r.levelDb) }, { "inputRmsDb", kPlayingLevelDb } };
    j["cpu"] = { { "monoPercent", num (r.cpu.monoPercent, 3) }, { "stereoPercent", num (r.cpu.stereoPercent, 3) }, { "worstBlockPercent", num (r.cpu.worstBlockPercent, 3) } };
    j["benchSeconds"] = num (r.seconds);
    return j;
}
} // namespace

int main (int argc, char** argv)
{
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();
    const auto elapsed = [&began] { return std::chrono::duration<double> (Clock::now() - began).count(); };

    Options o;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto value = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf (stderr, "%s needs a value\n", a.c_str()); std::exit (2); } return argv[++i]; };
        if      (a == "--family")        o.families = split (value());
        else if (a == "--id")            o.ids = split (value());
        else if (a == "--out")           o.out = value();
        else if (a == "--jobs")          o.jobs = std::atoi (value().c_str());
        else if (a == "--list")          o.list = true;
        else if (a == "--compare-all")   o.compareAll = true;
        else if (a == "--no-similarity") o.similarity = false;
        else { std::fprintf (stderr, "%s%s\n\n%s", a == "--help" ? "" : "Unknown option ", a == "--help" ? "" : a.c_str(), kHelp); return 2; }
    }
    catchCrashes();

    // --- the catalogue ---------------------------------------------------------------
    Registry registry;
    std::vector<std::string> clashes;
    {
        std::set<std::string> ids;
        for (const auto& family : effectFamilies())
        {
            Registry own;
            family.add (own);
            if (own.all().empty()) clashes.push_back (std::string ("the family '") + family.name + "' registers nothing");
            for (const auto& def : own.all())
            {
                if (! ids.insert (def->info.id).second) clashes.push_back ("the id '" + def->info.id + "' is used by two families");
                if (familyOf (def->info) != family.name) clashes.push_back ("the id '" + def->info.id + "' does not start with its family's name '" + family.name + "'");
            }
        }
    }
    registerAll (registry);

    std::vector<Report> reports, others;
    for (const auto& def : registry.all())
    {
        Report r; r.def = def.get();
        if (chosen (o, def->info)) reports.push_back (std::move (r)); else if (o.compareAll) others.push_back (std::move (r));
    }
    if (o.list)
    {
        for (const auto& r : reports) std::printf ("%-36s %s\n", r.def->info.id.c_str(), r.def->info.name.c_str());
        std::printf ("%d of %d effects\n", (int) reports.size(), (int) registry.all().size());
        return 0;
    }
    if (reports.empty())
    {
        std::fprintf (stderr, registry.all().empty() ? "No effects are registered.\n" : "No effect matches. --list shows them all.\n");
        return 2;
    }

    // --- measuring ----------------------------------------------------------------------
    const int cores = std::max (1, (int) std::thread::hardware_concurrency());
    const int jobs = o.jobs > 0 ? o.jobs : cores;
    const TestFiles files;
    Stereo phrase, wide;
    phrase.l = phrase.r = wide.l = guitarPhrase (48000.0);
    wide.r = guitarPhrase (48000.0, 1);
    const Picture dry = picture (phrase);
    const double dryLoudness = loudnessDb (phrase);

    const auto guarded = [] (Report& r, auto&& fn)
    {
        Now::effect = r.def->info.id.c_str();
        try { fn(); }
        catch (const std::exception& e) { r.problems.push_back ({ true, Now::step, std::string ("stopped: ") + e.what() }); }
        Now::effect = nullptr;
    };
    parallel ((int) reports.size(), jobs, reports, "Measuring", [&] (int i)
    {
        Report& r = reports[(size_t) i];
        const auto t0 = Clock::now();
        guarded (r, [&]
        {
            Setup setup { r.def, {} };
            Now::step = "loading a file";
            r.resourceKind = files.choose (*r.def, setup);
            r.stability = measureStability (setup);
            r.response = measureResponse (setup);
            for (double db : { -40.0, -20.0, -6.0 }) r.harmonics.push_back (measureHarmonics (setup, db));
            r.idle = measureIdle (setup);
            for (double fs : { 48000.0, 96000.0 }) r.latency.push_back (measureLatency (setup, fs));
            r.tail = measureTail (setup, r.idle.rmsDb);
            r.params = measureParams (setup, phrase, wide, r.stability.repeatDb);
            Now::step = "level";
            r.levelDb = loudnessDb (render (setup, defaults (r.def->info), phrase)) - dryLoudness;
            if (o.similarity) r.signature = measureSignature (setup, phrase, dry);
        });
        r.seconds = std::chrono::duration<double> (Clock::now() - t0).count();
    });
    const double measured = elapsed();

    // One after the other: neighbours on the same core and cache would slow them down.
    for (auto& r : reports)
    {
        if (! r.problems.empty()) continue; // stopped by an exception
        guarded (r, [&]
        {
            Setup setup { r.def, {} };
            files.choose (*r.def, setup);
            r.cpu = measureCpu (setup, phrase, wide);
            judge (r);
        });
    }

    // --- near-duplicates --------------------------------------------------------------------
    Json similarity;
    std::vector<std::string> twins;
    int alike = 0;
    if (o.similarity)
    {
        parallel ((int) others.size(), jobs, others, "Comparing", [&] (int i)
        {
            Report& r = others[(size_t) i];
            guarded (r, [&] { Setup setup { r.def, {} }; r.resourceKind = files.choose (*r.def, setup); r.signature = measureSignature (setup, phrase, dry); });
        });
        std::vector<const Report*> all;
        for (const auto* list : { &reports, &others }) for (const auto& r : *list) if (! r.signature.at[0].fine.empty()) all.push_back (&r);
        const int n = (int) all.size();
        // Rows: the chosen effects. With --compare-all the columns go on to the others.
        const int rows = (int) std::count_if (reports.begin(), reports.end(), [] (const Report& r) { return ! r.signature.at[0].fine.empty(); });
        std::vector<Likeness> table ((size_t) (n * n));
        std::atomic<int> next { 0 };
        std::vector<std::thread> threads;
        for (int t = 0; t < jobs; ++t) threads.emplace_back ([&] { for (int a; (a = next++) < rows;) for (int b = a + 1; b < n; ++b) table[(size_t) (a * n + b)] = likeness (all[(size_t) a]->signature, all[(size_t) b]->signature); });
        for (auto& t : threads) t.join();

        // Copies first, then pairs that only meet at one setting; closest first.
        std::vector<std::pair<int, int>> pairs;
        for (int a = 0; a < rows; ++a) for (int b = a + 1; b < n; ++b) if (table[(size_t) (a * n + b)].same > 0) pairs.push_back ({ a, b });
        const auto of = [&] (std::pair<int, int> p) -> const Likeness& { return table[(size_t) (p.first * n + p.second)]; };
        std::sort (pairs.begin(), pairs.end(), [&] (auto x, auto y) { return of (x).copy != of (y).copy ? of (x).copy : of (x).closest < of (y).closest; });

        // The waveforms themselves, for the closest pairs: near 1 means the same algorithm.
        std::vector<double> correlation (pairs.size(), std::nan (""));
        parallel ((int) std::min<size_t> (pairs.size(), 60), jobs, {}, "Comparing waveforms", [&] (int i)
        {
            const auto& p = pairs[(size_t) i];
            const auto play = [&] (const EffectDef& def)
            {
                Setup setup { &def, {} };
                files.choose (def, setup);
                return render (setup, signatureSettings (def.info, (size_t) of (p).at), phrase);
            };
            correlation[(size_t) i] = bestCorrelation (play (*all[(size_t) p.first]->def), play (*all[(size_t) p.second]->def));
        });

        Json list = Json::array(), ids = Json::array(), matrix = Json::array();
        std::vector<int> group ((size_t) n);
        std::iota (group.begin(), group.end(), 0);
        const auto root = [&group] (int i) { while (group[(size_t) i] != i) i = group[(size_t) i]; return i; };
        for (size_t i = 0; i < pairs.size(); ++i)
        {
            const auto& p = pairs[i];
            const std::string &a = all[(size_t) p.first]->def->info.id, &b = all[(size_t) p.second]->def->info.id;
            const Likeness& l = of (p);
            Json settings;
            for (size_t k = 0; k < 4; ++k) settings[kSignatureNames[k]] = l.mean[k] < 0.0 ? Json (nullptr) : num (l.mean[k]);
            list.push_back ({ { "a", a }, { "b", b }, { "copy", l.copy }, { "distanceDb", num (l.closest) }, { "correlation", num (correlation[i], 4) }, { "perSetting", settings } });
            if (l.copy) group[(size_t) root (p.second)] = root (p.first);
            else twins.push_back ("  " + a + " and " + b + text (": %.2f dB apart (%s)", l.closest, kSignatureNames[l.at]) + (std::isnan (correlation[i]) ? "" : text (", correlation %.3f", correlation[i])));
        }
        std::map<int, std::string> groups;
        for (int i = 0; i < n; ++i) { auto& g = groups[root (i)]; g += (g.empty() ? "  " : ", ") + all[(size_t) i]->def->info.id; }
        std::vector<std::string> whole;
        for (const auto& [first, names] : groups) if (names.find (',') != std::string::npos) whole.push_back (names + ": the same wherever the knobs stand");
        twins.insert (twins.begin(), whole.begin(), whole.end());
        alike = (int) pairs.size();
        for (const auto* r : all) ids.push_back (r->def->info.id);
        for (int a = 0; a < rows; ++a)
        {
            Json row = Json::array();
            for (int b = a + 1; b < n; ++b) { const double d = table[(size_t) (a * n + b)].closest; row.push_back (d > 999.0 ? Json (nullptr) : num (d)); }
            matrix.push_back (row);
        }
        similarity = { { "about", "Mean difference in dB between third-octave pictures of the same guitar phrase after matching the level, at the setting where two effects come closest. "
                                  "Row i holds effect i against i + 1, i + 2, ... null: nothing to compare, one of them does nothing to the sound." },
                       { "sameBelowDb", limits::kSameMeanDb }, { "pairs", list }, { "ids", ids }, { "matrix", matrix } };
    }

    // --- results ------------------------------------------------------------------------------
    Json results { { "format", 1 }, { "seconds", num (elapsed()) }, { "catalogue", clashes }, { "effects", Json::array() } };
    int failed = 0, look = 0;
    for (const auto& r : reports)
    {
        results["effects"].push_back (toJson (r));
        if (r.failed()) ++failed; else if (! r.problems.empty()) ++look;
        const double thd = r.harmonics.size() > 1 ? r.harmonics[1].thdPercent : 0.0;
        std::printf ("%-4s  %-30s level %+5.1f dB  THD %6.2f %%  noise %5.0f dBFS  CPU %5.2f %%\n", r.failed() ? "FAIL" : (r.problems.empty() ? "ok" : "look"),
                     r.def->info.id.c_str(), r.levelDb, thd, r.idle.rmsDb, r.cpu.monoPercent);
        for (const auto& p : r.problems) std::printf ("        %s %s: %s\n", p.fail ? "FAIL" : "look", p.check.c_str(), p.text.c_str());
    }
    results["similarity"] = similarity;
    if (! twins.empty())
    {
        std::printf ("\nAlmost identical:\n");
        for (size_t i = 0; i < std::min<size_t> (twins.size(), 40); ++i) std::printf ("%s\n", twins[i].c_str());
        if (twins.size() > 40) std::printf ("  and %d more in the JSON\n", (int) twins.size() - 40);
    }
    for (const auto& c : clashes) std::printf ("FAIL  catalogue: %s\n", c.c_str());

    const std::filesystem::path path (o.out);
    if (path.has_parent_path()) { std::error_code ignored; std::filesystem::create_directories (path.parent_path(), ignored); }
    std::ofstream file (path);
    file << results.dump (1, ' ', false, Json::error_handler_t::replace) << "\n";
    file.close();
    if (! file) { std::fprintf (stderr, "Cannot write %s\n", o.out.c_str()); return 2; }
    std::printf ("\n%d effects, %d failed, %d to look at, %d pairs alike. %.1f s measuring, %.1f s in all. Details in %s\n",
                 (int) reports.size(), failed, look, alike, measured, elapsed(), o.out.c_str());
    return failed > 0 || ! clashes.empty() ? 1 : 0;
}
