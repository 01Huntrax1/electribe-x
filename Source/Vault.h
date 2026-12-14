#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace esx
{
/**
 * Sound Vault: a shared library folder <Documents>/ElectribeX/Samples.
 * Samples loaded into a part are copied here automatically; files can be added, renamed and deleted.
 * Only plain file names inside the folder are accepted (no paths).
 */
namespace Vault
{
    inline const char* audioWildcard() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"; }

    inline juce::File folder()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ElectribeX").getChildFile ("Samples");
        dir.createDirectory();
        return dir;
    }

    inline bool isAudioName (const juce::String& n)
    {
        return n.endsWithIgnoreCase (".wav") || n.endsWithIgnoreCase (".aif") || n.endsWithIgnoreCase (".aiff")
            || n.endsWithIgnoreCase (".flac") || n.endsWithIgnoreCase (".ogg") || n.endsWithIgnoreCase (".mp3");
    }

    inline juce::String safeName (juce::String n)
    {
        n = juce::File::createLegalFileName (n.trim()).substring (0, 120);
        return n;
    }

    inline juce::Array<juce::File> list()
    {
        juce::Array<juce::File> out;
        for (auto& f : folder().findChildFiles (juce::File::findFiles, false))
            if (isAudioName (f.getFileName())) out.add (f);
        struct Cmp { static int compareElements (const juce::File& a, const juce::File& b)
                     { return a.getFileName().compareIgnoreCase (b.getFileName()); } } cmp;
        out.sort (cmp);
        return out;
    }

    inline bool isInVault (const juce::File& f) { return f.getParentDirectory() == folder(); }

    /** Copies a file into the vault (skips exact duplicates, picks a unique name). Returns the vault file, or {} on failure. */
    inline juce::File add (const juce::File& src)
    {
        if (! src.existsAsFile()) return {};
        if (isInVault (src)) return src;
        auto dir = folder();
        auto name = safeName (src.getFileName());
        if (name.isEmpty()) name = "sample.wav";
        if (! isAudioName (name)) name += ".wav";

        auto stem = juce::File (name).getFileNameWithoutExtension(), ext = juce::File (name).getFileExtension();
        for (auto& f : list())
            if (f.getSize() == src.getSize() && f.getFileNameWithoutExtension().startsWithIgnoreCase (stem)) return f;

        auto dst = dir.getChildFile (name);
        for (int n = 2; dst.exists() && n < 1000; ++n) dst = dir.getChildFile (stem + " (" + juce::String (n) + ")" + ext);
        return src.copyFileTo (dst) ? dst : juce::File();
    }

    inline juce::File rename (const juce::File& f, const juce::String& newStem)
    {
        auto stem = safeName (newStem);
        if (stem.isEmpty() || ! isInVault (f)) return {};
        auto dst = folder().getChildFile (stem + f.getFileExtension());
        if (dst == f) return f;
        if (dst.exists()) return {};
        return f.moveFileTo (dst) ? dst : juce::File();
    }

    inline bool remove (const juce::File& f) { return isInVault (f) && f.deleteFile(); }
}
}
