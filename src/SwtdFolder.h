#pragma once
/* SwtdFolder.h: where a plugin keeps the player's own files. All plugins share one main folder in Documents
 * (user wish 11.12.2026: one folder instead of one per plugin directly in Documents):
 *
 *   swtd::folder::of ("F1VE")   // Documents/swtdr34mz/F1VE  (not created here; callers create what they write)
 *   swtd::folder::root()        // Documents/swtdr34mz
 *
 * Documents when the plugin may write there, else the user's AppData / Library (Windows Controlled folder access,
 * OneDrive). A plugin's folder that an older version left directly in Documents moves in by itself, once, the first
 * time of() is asked for that name: renamed in one step (or copied when that fails; the old one sits in AppData:
 * copied too). Only ever once (mark .old-folders-merged): what the player moves or deletes later stays gone.
 * Ask of() for every name the plugin reads (also former names: of ("PEEK")), so each one comes along. */
#include <juce_core/juce_core.h>
#include <mutex>

namespace swtd::folder {

/* Documents if the plugin may write there, else the user's AppData (checked once) */
inline juce::File base()
{
    static juce::File chosen;
    static std::once_flag once;
    std::call_once(once, [] {
        auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
        auto probe = docs.getChildFile("swtdr34mz-write-test.tmp");
        bool ok = docs.isDirectory() && probe.replaceWithText("ok") && probe.existsAsFile();
        probe.deleteFile();
        chosen = ok ? docs : juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    });
    return chosen;
}

inline juce::File root() { return base().getChildFile("swtdr34mz"); }

/* copies the files of from that to lacks (any depth); never overwrites */
inline void copyMissing(const juce::File &from, const juce::File &to)
{
    for (auto &f : from.findChildFiles(juce::File::findFiles, true, "*")) {
        auto t = to.getChildFile(f.getRelativePathFrom(from));
        if (t.exists())
            continue;
        t.getParentDirectory().createDirectory();
        f.copyFileTo(t);
    }
}

inline juce::File of(const juce::String &name)
{
    auto now = root().getChildFile(name);
    static std::mutex lock;
    static juce::StringArray done;
    std::lock_guard<std::mutex> g(lock);
    if (done.contains(name))
        return now;
    done.add(name);
    /* once only (bug 14.12.2026, zappadave: presets the player moved or deleted came back on every start, the copy
     * ran each time). A main folder that exists already was filled by an earlier version: just mark it. */
    auto mark = now.getChildFile(".old-folders-merged");
    if (mark.existsAsFile())
        return now;
    if (now.isDirectory()) {
        mark.replaceWithText("1");
        return now;
    }
    auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto oldDocs = docs.getChildFile(name), oldApp = appData.getChildFile(name);
    if (oldDocs.isDirectory() && oldDocs != now) {
        root().createDirectory();
        if (!oldDocs.moveFileTo(now))
            copyMissing(oldDocs, now);
    }
    /* AppData/<name> also holds window size and welcome marks, read there: copied, never moved */
    if (base() == appData && oldApp.isDirectory() && oldApp != now)
        copyMissing(oldApp, now);
    if (now.isDirectory())
        mark.replaceWithText("1");
    return now;
}

} // namespace swtd::folder
