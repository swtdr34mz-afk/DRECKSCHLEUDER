#pragma once
/* The player's own presets, in folders: every subfolder of the preset folder is a category (Bass, Pluck, Pads ...),
 * at any depth ("Bass/Sub" shows as "Bass / Sub"). Order: loose files first, then the folders A-Z, "Legacy" last.
 * Each folder is read once in a scan; files keep their own sort order inside a folder.
 *
 *   for (auto &e : swtd::presets::scan (folder, "*.fake5"))   // e.file, e.category ("" = no folder)
 *   swtd::presets::addHeaders (menu ...)                       // see below: one section header per category
 *
 * Presets left in another place come along by themselves, once: the same folder in Documents vs AppData, inside or
 * outside the main folder swtdr34mz (a plugin
 * that falls back to AppData when Documents is blocked), and a former name of the plugin's folder when the call
 * names it: scan (folder, "*.fake5", {"FAKE5"}). Copied, never moved, overwritten or deleted; Legacy is left out.
 */
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
#include <mutex>

namespace swtd::presets {

struct Entry {
    juce::File file;
    juce::String category;   /* "" for a file directly in the preset folder */
};

inline juce::String categoryOf(const juce::File &f, const juce::File &root)
{
    auto rel = f.getParentDirectory().getRelativePathFrom(root).replaceCharacter('\\', '/');
    if (rel == "." || rel.isEmpty() || rel.startsWith(".."))
        return {};
    return rel.replace("/", " / ");
}

/* the player's own presets from the other places (see the top), copied once into root */
inline void gatherOnce(const juce::File &root, const juce::String &pattern, const juce::StringArray &formerNames)
{
    static std::mutex lock;
    static juce::StringArray done;
    std::lock_guard<std::mutex> g(lock);
    if (done.contains(root.getFullPathName()))
        return;
    done.add(root.getFullPathName());
    auto mark = root.getChildFile(".own-presets-gathered");
    if (mark.existsAsFile())
        return;
    auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
         appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    /* the shared main folder first (SwtdFolder.h), then the places older versions used */
    juce::File bases[] = {docs.getChildFile("swtdr34mz"), appData.getChildFile("swtdr34mz"), docs, appData};
    juce::String rel;                                   /* e.g. "F1VE/Programs" */
    for (auto &b : bases)
        if (root.isAChildOf(b)) {
            rel = root.getRelativePathFrom(b).replaceCharacter('\\', '/');
            break;
        }
    if (rel.isEmpty())
        return;
    auto first = rel.upToFirstOccurrenceOf("/", false, false), rest = rel.fromFirstOccurrenceOf("/", true, false);
    juce::StringArray names(first);
    names.addArray(formerNames);
    bool found = false;
    for (auto &b : bases)
        for (auto &n : names) {
            auto from = b.getChildFile(n + rest);
            if (from == root || !from.isDirectory())
                continue;
            for (auto &f : from.findChildFiles(juce::File::findFiles, true, pattern)) {
                auto r = f.getRelativePathFrom(from).replaceCharacter('\\', '/');
                if (r.upToFirstOccurrenceOf("/", false, false).equalsIgnoreCase("Legacy") || r.startsWithChar('.'))
                    continue;
                auto to = root.getChildFile(r);
                if (to.exists())
                    continue;
                to.getParentDirectory().createDirectory();
                found = f.copyFileTo(to) || found;
            }
        }
    if (root.isDirectory() || found)
        mark.replaceWithText("1");
}

/* all files matching pattern (e.g. "*.fake5", or "*.a;*.b") below root, any depth; hidden folders skipped */
inline std::vector<Entry> scan(const juce::File &root, const juce::String &pattern, const juce::StringArray &formerNames = {},
                               int maxDepth = 4)
{
    gatherOnce(root, pattern, formerNames);
    std::vector<Entry> out;
    if (!root.isDirectory())
        return out;
    auto loose = root.findChildFiles(juce::File::findFiles, false, pattern);
    loose.sort();
    for (auto &f : loose)
        out.push_back({f, {}});

    struct Walk {
        static void folders(const juce::File &dir, int depth, int maxDepth, juce::Array<juce::File> &list)
        {
            if (depth > maxDepth)
                return;
            auto subs = dir.findChildFiles(juce::File::findDirectories, false);
            subs.sort();
            for (auto &d : subs) {
                if (d.getFileName().startsWithChar('.') || d.getFileName().startsWithChar('_'))
                    continue;
                list.add(d);
                folders(d, depth + 1, maxDepth, list);
            }
        }
    };
    juce::Array<juce::File> dirs;
    Walk::folders(root, 1, maxDepth, dirs);
    /* "Legacy" (the old factory bank kept for earlier players) after every folder of the player's own */
    juce::Array<juce::File> legacy;
    for (int i = dirs.size(); --i >= 0;)
        if (dirs[i].getRelativePathFrom(root).replaceCharacter('\\', '/').upToFirstOccurrenceOf("/", false, false)
                .equalsIgnoreCase("Legacy"))
            legacy.insert(0, dirs.removeAndReturn(i));
    dirs.addArray(legacy);

    for (auto &d : dirs) {
        auto files = d.findChildFiles(juce::File::findFiles, false, pattern);
        files.sort();
        auto cat = categoryOf(files.isEmpty() ? d.getChildFile("x") : files[0], root);
        for (auto &f : files)
            out.push_back({f, cat});
    }
    return out;
}

/* only the files (for code that keeps a plain list) */
inline juce::Array<juce::File> files(const juce::File &root, const juce::String &pattern, const juce::StringArray &formerNames = {})
{
    juce::Array<juce::File> a;
    for (auto &e : scan(root, pattern, formerNames))
        a.add(e.file);
    return a;
}

/* the player's presets into a menu: loose ones directly, every category as its own submenu (ticked when the sound
 * playing is in it). add(menu, i) puts entry i into the menu it is given; current = index of the sound playing or -1 */
template <typename Add>
void addGrouped(juce::PopupMenu &m, const std::vector<juce::String> &categories, int current, Add add)
{
    for (size_t i = 0; i < categories.size(); i++)
        if (categories[i].isEmpty())
            add(m, (int)i);
    juce::StringArray done;
    for (size_t i = 0; i < categories.size(); i++) {
        auto c = categories[i];
        if (c.isEmpty() || done.contains(c))
            continue;
        done.add(c);
        juce::PopupMenu sub;
        bool here = false;
        for (size_t j = i; j < categories.size(); j++)
            if (categories[j] == c) {
                add(sub, (int)j);
                here = here || (int)j == current;
            }
        m.addSubMenu(c.toUpperCase(), sub, true, nullptr, here);
    }
}

} // namespace swtd::presets
