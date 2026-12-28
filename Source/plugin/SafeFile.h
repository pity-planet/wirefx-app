#pragma once
// A file of the player's is never written over. The new one is written beside it, read back from
// the disk, compared with what was meant, and only then takes its place. Whatever goes wrong on
// the way, the old one is still there and the reason is said.
#include <juce_core/juce_core.h>

#include <functional>

namespace safefile
{
inline std::function<void (const juce::File&)> onTheWay;     // for the tests: what a bad disk does to the new file

// reads: whether the text makes sense to whoever opens it later.
inline bool replace (const juce::File& file, const juce::String& text, const std::function<bool (const juce::String&)>& reads, juce::String& error)
{
    using namespace juce;
    const auto name = file.getFileName(); const auto size = text.getNumBytesAsUTF8();
    file.getParentDirectory().createDirectory();
    TemporaryFile fresh (file, TemporaryFile::useHiddenFile);
    {
        FileOutputStream out (fresh.getFile());
        if (out.failedToOpen()) { error = "The folder of " + name + " cannot be written to"; return false; }
        const bool written = out.write (text.toRawUTF8(), size); out.flush();
        if (! written || out.getStatus().failed()) { error = "The disk does not take " + name + ". It may be full"; return false; }
    }
    if (onTheWay) onTheWay (fresh.getFile());
    MemoryBlock back;
    if (! fresh.getFile().loadFileAsData (back) || back.getSize() != size || std::memcmp (back.getData(), text.toRawUTF8(), size) != 0)
    {
        error = name + " did not reach the disk whole" + (file.existsAsFile() ? ". The old one is kept" : ""); return false;
    }
    if (reads && ! reads (String::fromUTF8 (static_cast<const char*> (back.getData()), (int) back.getSize())))
    {
        error = name + " could not be read again" + (file.existsAsFile() ? ". The old one is kept" : ""); return false;
    }
    if (! fresh.overwriteTargetFileWithTemporary()) { error = name + " is in use by another program"; return false; }
    return true;
}
}
