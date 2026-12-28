#include "Lost.h"

#include "../dsp/blocks/FileSupport.h"
#include "Brand.h"

using namespace juce;

namespace lost
{
namespace
{
constexpr int kFolders = 16, kMostFiles = 20000;
File list() { return (testFolder != File() ? testFolder : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (brand::file)).getChildFile ("Folders.txt"); }
StringArray folders() { StringArray all; all.addLines (list().loadFileAsString()); all.removeEmptyStrings(); while (all.size() > kFolders) all.remove (all.size() - 1); return all; }
}

File samples() { return (testFolder != File() ? testFolder : brand::documents()).getChildFile ("Samples"); }

void remember (const StringArray& files)
{
    auto all = folders(); const auto before = all; for (const auto& f : files) { const auto dir = File (f).getParentDirectory().getFullPathName(); all.removeString (dir, true); all.insert (0, dir); } while (all.size() > kFolders) all.remove (all.size() - 1);
    if (all != before) { list().getParentDirectory().createDirectory(); list().replaceWithText (all.joinIntoString ("\n"), false, false, "\n"); }
}

File find (const String& path)
{
    const auto name = path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false), above = path.replaceCharacter ('\\', '/').upToLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("/", false, false); if (name.isEmpty()) return {};
    // One with the same folder above it is the better one: many maps have a C4.wav.
    File best; int seen = 0; auto places = folders(); places.insert (0, samples().getFullPathName());
    for (const auto& p : places)
    {
        const File dir (p); if (! dir.isDirectory()) continue; if (const auto f = dir.getChildFile (name); f.existsAsFile()) { if (dir.getFileName().equalsIgnoreCase (above)) return f; if (best == File()) best = f; }
        for (const auto& e : RangedDirectoryIterator (dir, true, name, File::findFiles)) { if (++seen > kMostFiles) return best; const auto f = e.getFile(); if (f.getParentDirectory().getFileName().equalsIgnoreCase (above)) return f; if (best == File()) best = f; }
    }
    return best;
}
void listen() { mr::file::finder() = [] (const std::string& gone) { const auto f = find (String::fromUTF8 (gone.c_str())); return f == File() ? std::string() : f.getFullPathName().toStdString(); }; }
} // namespace lost
