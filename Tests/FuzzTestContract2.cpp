// General checks of the op-amp, starved, octave and jet fuzzes and of all behavioural ones.
#include "FuzzTestContract.h"

int main (int argc, char** argv)
{
    const auto wanted = [&] (const char* id) { return argc < 2 || std::string (id) == std::string ("fuzz.") + argv[1]; };
    // The rectifier pair of fuzz.quarry snaps over between two samples; with its edges
    // resolved in small steps this is what is left.
    for (const char* id : { "fuzz.tuff", "fuzz.geyser", "fuzz.kestrel", "fuzz.quarry", "fuzz.contrail" }) if (wanted (id)) fuzztest::contract (id, std::string (id) == "fuzz.quarry" ? -74.0 : -78.0);
    for (const char* id : { "fuzz.wisp", "fuzz.trench", "fuzz.workbench", "fuzz.fork", "fuzz.kelp", "fuzz.tinder", "fuzz.fjord" }) if (wanted (id)) fuzztest::contract (id);
    // The edges of fuzz.cellar stand where they belong within a step; the op-amp in front of them does not know that.
    if (wanted ("fuzz.cellar")) fuzztest::contract ("fuzz.cellar", -66.0);
    // The oscillator of fuzz.siren is a tone of its own and stands between the harmonics.
    if (wanted ("fuzz.siren")) fuzztest::contract ("fuzz.siren", 0.0);

    fuzztest::title ("family");
    mr::Registry r; mr::registerFuzz (r);
    fuzztest::between ("blocks registered", (double) r.all().size(), 48, 48);
    int circuits = 0;
    for (const auto& d : r.all()) { circuits += d->info.method == mr::Method::circuit ? 1 : 0; if (d->info.category != "Fuzz" || d->info.note.empty() || d->info.reference.empty()) fuzztest::yes (d->info.id + " says what it is", false); }
    fuzztest::between ("of them solved circuits", circuits, 33, 33);
    return fuzztest::finish();
}
