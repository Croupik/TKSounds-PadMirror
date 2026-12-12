#include "Kits.h"
#include "SampleLibrary.h"

namespace pm::kit
{
    namespace
    {
        const juce::Identifier kitTag ("PadMirrorKit"), padTag ("Pad"), nameAttr ("name"), versionAttr ("version"), scopeAttr ("scope"),
                               indexAttr ("index"), fileAttr ("file"), gainAttr ("gain"), panAttr ("pan"),
                               pitchAttr ("pitch"), gateAttr ("gate"), outputAttr ("output"),
                               characterAttr ("character"), trimStartAttr ("trimStart"), trimEndAttr ("trimEnd"),
                               attackAttr ("attack"), releaseAttr ("release"), chokeAttr ("choke");

        /** Kolejność czytania siatki: 7 8 9 / 4 5 6 / 1 2 3 / . 0 enter (indeksy w grupie). */
        constexpr int readingOrder[padsPerGroup] = { 9, 10, 11, 6, 7, 8, 3, 4, 5, 0, 1, 2 };

        void addAudioFiles (const juce::File& f, juce::Array<juce::File>& out, int depth)
        {
            if (f.isDirectory())
            {
                if (depth > 2)
                    return;
                auto children = f.findChildFiles (juce::File::findFilesAndDirectories, false, "*",
                                                  juce::File::FollowSymlinks::no);
                children.sort();   // dalsze sortowanie naturalne robi collectAudioFiles
                for (auto& c : children)
                    if (! c.isHidden())
                        addAudioFiles (c, out, depth + 1);
            }
            else if (SampleLibrary::isSupportedFile (f.getFullPathName()))
            {
                out.addIfNotAlreadyThere (f);
            }
        }

        juce::StringArray letterTokens (const juce::String& name)
        {
            juce::String clean;
            for (auto c : name.toLowerCase())
                clean += juce::CharacterFunctions::isLetter (c) ? c : (juce::juce_wchar) ' ';
            return juce::StringArray::fromTokens (clean, " ", "");
        }
    }

    juce::String withoutKitPrefix (const juce::String& name)
    {
        auto digit = [&] (int i) { return i < name.length() && juce::CharacterFunctions::isDigit (name[i]); };
        if (name.length() > 3 && digit (0) && digit (1) && name[2] == ' ')
            return name.substring (3);
        if (name.length() > 4 && name[0] >= 'a' && name[0] <= 'd' && digit (1) && digit (2) && name[3] == ' ')
            return name.substring (4);
        return name;
    }

    juce::File getKitsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("TKSounds").getChildFile ("PadMirror").getChildFile ("Kits");
    }

    juce::Array<juce::File> collectAudioFiles (const juce::StringArray& paths)
    {
        juce::Array<juce::File> files;
        for (auto& p : paths)
            addAudioFiles (juce::File (p), files, 0);

        struct Natural
        {
            static int compareElements (const juce::File& a, const juce::File& b)
            {
                // najpierw folder (pliki jednego folderu = jeden kit razem), potem nazwa
                const int byFolder = a.getParentDirectory().getFullPathName().compareNatural (b.getParentDirectory().getFullPathName());
                return byFolder != 0 ? byFolder : a.getFileName().compareNatural (b.getFileName());
            }
        } natural;
        files.sort (natural, true);
        return files;
    }

    int drumSlotForName (const juce::String& fileName)
    {
        const auto tokens = letterTokens (fileName);
        auto has = [&] (std::initializer_list<const char*> words)
        {
            for (auto& t : tokens)
                for (auto* w : words)
                    if (t == w)
                        return true;
            return false;
        };
        auto contains = [&] (std::initializer_list<const char*> parts)
        {
            for (auto& t : tokens)
                for (auto* p : parts)
                    if (t.contains (p))
                        return true;
            return false;
        };

        const bool hat = contains ({ "hihat" }) || has ({ "hat", "hats", "hh", "openhat", "ophat", "closedhat", "clhat" });
        if (has ({ "oh", "ohh", "ohat", "openhat", "ophat" }) || (hat && contains ({ "open" })))
            return 4;                                                           // "2" - hat otwarty
        if (hat || has ({ "ch", "chh", "chat" }))
            return 3;                                                           // "1" - hat zamknięty
        if (contains ({ "kick", "bassdrum" }) || has ({ "bd", "kik", "kck" }))
            return 0;                                                           // "."
        if (contains ({ "snare" }) || has ({ "sd", "snr", "sn" }))
            return 1;                                                           // "0"
        if (contains ({ "clap" }) || has ({ "cp", "clp" }))
            return 2;                                                           // "enter"
        return -1;
    }

    std::vector<std::pair<int, juce::File>> assignToGroup (const juce::Array<juce::File>& files)
    {
        std::vector<std::pair<int, juce::File>> result;
        std::array<bool, padsPerGroup> taken {};
        juce::Array<juce::File> rest;

        for (auto& f : files)
        {
            const int slot = drumSlotForName (f.getFileNameWithoutExtension());
            if (slot >= 0 && ! taken[(size_t) slot])
            {
                taken[(size_t) slot] = true;
                result.emplace_back (slot, f);
            }
            else
            {
                rest.add (f);
            }
        }

        int next = 0;
        for (auto& f : rest)
        {
            while (next < padsPerGroup && taken[(size_t) readingOrder[next]])
                ++next;
            if (next >= padsPerGroup)
                break;
            taken[(size_t) readingOrder[next]] = true;
            result.emplace_back (readingOrder[next], f);
        }

        std::sort (result.begin(), result.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        return result;
    }

    std::vector<juce::Array<juce::File>> splitIntoGroups (const juce::Array<juce::File>& files, int maxGroups)
    {
        std::vector<juce::Array<juce::File>> groups;
        if (files.isEmpty() || maxGroups <= 0 || files.size() > maxGroups * padsPerGroup)
            return groups;

        // wg folderów: kolejność folderów jak pierwsze wystąpienie w liście
        juce::Array<juce::File> folders;
        for (auto& f : files)
            folders.addIfNotAlreadyThere (f.getParentDirectory());
        for (auto& dir : folders)
        {
            juce::Array<juce::File> current;
            for (auto& f : files)
            {
                if (f.getParentDirectory() != dir)
                    continue;
                current.add (f);
                if (current.size() == padsPerGroup)
                {
                    groups.push_back (current);
                    current.clear();
                }
            }
            if (! current.isEmpty())
                groups.push_back (current);
        }
        if ((int) groups.size() <= maxGroups)
            return groups;

        groups.clear();
        for (int i = 0; i < files.size(); i += padsPerGroup)
        {
            juce::Array<juce::File> chunk;
            for (int j = i; j < juce::jmin (files.size(), i + padsPerGroup); ++j)
                chunk.add (files[j]);
            groups.push_back (chunk);
        }
        return groups;
    }

    juce::Array<juce::File> listKits()
    {
        juce::Array<juce::File> kits;
        for (auto& d : getKitsFolder().findChildFiles (juce::File::findDirectories, false, "*", juce::File::FollowSymlinks::no))
            if (d.getChildFile (kitFileName).existsAsFile())
                kits.add (d);

        struct ByName
        {
            static int compareElements (const juce::File& a, const juce::File& b)
            { return a.getFileName().compareNatural (b.getFileName()); }
        } byName;
        kits.sort (byName, true);
        return kits;
    }

    Kit loadKit (const juce::File& folder)
    {
        Kit kit;
        kit.folder = folder;
        kit.name = folder.getFileName();

        auto xml = juce::parseXML (folder.getChildFile (kitFileName));
        if (xml == nullptr)
            return kit;
        const auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.hasType (kitTag))
            return kit;

        kit.name = tree.getProperty (nameAttr, kit.name).toString();
        kit.allGroups = tree.getProperty (scopeAttr).toString() == "all";
        const int maxIndex = kit.allGroups ? numPads : padsPerGroup;
        for (const auto p : tree)
        {
            if (! p.hasType (padTag))
                continue;
            PadEntry e;
            e.index = (int) p.getProperty (indexAttr, -1);
            const auto rel = p.getProperty (fileAttr).toString();
            if (e.index < 0 || e.index >= maxIndex || rel.isEmpty() || rel.containsAnyOf ("/\\:"))
                continue;     // tylko pliki w folderze kitu
            e.file = folder.getChildFile (rel);
            if (! e.file.existsAsFile())
                continue;
            e.gainDb = juce::jlimit (-48.0f, 12.0f, (float) p.getProperty (gainAttr, 0.0f));
            e.pan = juce::jlimit (-1.0f, 1.0f, (float) p.getProperty (panAttr, 0.0f));
            e.pitch = juce::jlimit (-24.0f, 24.0f, (float) p.getProperty (pitchAttr, 0.0f));
            e.gate = juce::jlimit (0, 1, (int) p.getProperty (gateAttr, 0));
            e.output = juce::jlimit (0, 16, (int) p.getProperty (outputAttr, 0));
            e.character = juce::jlimit (0, 3, (int) p.getProperty (characterAttr, 0));
            e.trimStart = juce::jlimit (0.0f, 1.0f, (float) p.getProperty (trimStartAttr, 0.0f));
            e.trimEnd = juce::jlimit (e.trimStart, 1.0f, (float) p.getProperty (trimEndAttr, 1.0f));
            e.attack = juce::jlimit (0, 255, (int) p.getProperty (attackAttr, 0));
            e.release = juce::jlimit (0, 255, (int) p.getProperty (releaseAttr, 255));
            e.choke = juce::jlimit (0, 1, (int) p.getProperty (chokeAttr, 0));
            if (kit.find (e.index) == nullptr)
                kit.pads.push_back (e);
        }
        return kit;
    }

    juce::File writeKit (const juce::File& kitsRoot, const juce::String& name, const std::vector<PadEntry>& entries,
                         bool allGroups, juce::String& errorOut)
    {
        const auto legal = juce::File::createLegalFileName (name.trim());
        if (legal.isEmpty())
        {
            errorOut = "kit name is empty";
            return {};
        }
        if (entries.empty())
        {
            errorOut = allGroups ? "no samples on the pads" : "no samples in this group";
            return {};
        }

        // najpierw do folderu tymczasowego - stary kit o tej nazwie znika dopiero, gdy nowy jest gotowy
        const auto folder = kitsRoot.getChildFile (legal);
        const auto temp = kitsRoot.getChildFile ("." + legal + ".new");
        temp.deleteRecursively();
        if (! temp.createDirectory())
        {
            errorOut = "cannot create " + temp.getFullPathName();
            return {};
        }

        juce::ValueTree tree (kitTag);
        tree.setProperty (nameAttr, name.trim(), nullptr);
        tree.setProperty (versionAttr, 2, nullptr);
        if (allGroups)
            tree.setProperty (scopeAttr, "all", nullptr);

        for (auto& e : entries)
        {
            // numer i etykieta pada na początku nazwy: kit czytelny także w eksploratorze plików
            auto baseName = juce::File::createLegalFileName (e.file.getFileName());
            baseName = withoutKitPrefix (baseName);    // plik z kitu: bez starego numeru (zapis kitu wczytanego z kitu)
            // grupa: "01 ", cały zestaw: "a01 " (grupa + numer pada w grupie)
            const auto number = juce::String (indexInGroup (e.index) + 1).paddedLeft ('0', 2);
            const auto prefix = allGroups ? juce::String::charToString ((juce::juce_wchar) groupLetter (groupOfPad (e.index))) + number
                                          : number;
            const auto target = temp.getChildFile (prefix + " " + baseName);
            if (! e.file.copyFileTo (target))
            {
                temp.deleteRecursively();
                errorOut = "cannot copy " + e.file.getFileName();
                return {};
            }

            juce::ValueTree p (padTag);
            p.setProperty (indexAttr, e.index, nullptr);
            p.setProperty (fileAttr, target.getFileName(), nullptr);
            p.setProperty (gainAttr, e.gainDb, nullptr);
            p.setProperty (panAttr, e.pan, nullptr);
            p.setProperty (pitchAttr, e.pitch, nullptr);
            p.setProperty (gateAttr, e.gate, nullptr);
            p.setProperty (outputAttr, e.output, nullptr);
            p.setProperty (characterAttr, e.character, nullptr);
            p.setProperty (trimStartAttr, e.trimStart, nullptr);
            p.setProperty (trimEndAttr, e.trimEnd, nullptr);
            p.setProperty (attackAttr, e.attack, nullptr);
            p.setProperty (releaseAttr, e.release, nullptr);
            p.setProperty (chokeAttr, e.choke, nullptr);
            tree.appendChild (p, nullptr);
        }

        if (auto xml = tree.createXml(); xml == nullptr || ! xml->writeTo (temp.getChildFile (kitFileName)))
        {
            temp.deleteRecursively();
            errorOut = "cannot write kit.xml";
            return {};
        }

        if (folder.exists() && ! folder.deleteRecursively())
        {
            temp.deleteRecursively();
            errorOut = "cannot replace kit " + legal + " (file in use?)";
            return {};
        }
        if (! temp.moveFileTo (folder))
        {
            errorOut = "cannot rename kit folder";
            return {};
        }
        return folder;
    }

    juce::File saveGroup (const SampleLibrary& library, int group, const juce::String& name, juce::String& errorOut)
    {
        const bool all = group < 0;
        std::vector<PadEntry> entries;
        for (int i = 0; i < (all ? numPads : padsPerGroup); ++i)
        {
            const int pad = all ? i : padFromGroupIndex (group, i);
            const auto info = library.getPadInfo (pad);
            if (info.state != SampleLibrary::PadState::loaded || ! juce::File (info.path).existsAsFile())
                continue;

            const auto& s = library.settings (pad);
            PadEntry e;
            e.index = i;
            e.file = juce::File (info.path);
            e.gainDb = s.gainDb.load();
            e.pan = s.pan.load();
            e.pitch = s.pitch.load();
            e.gate = s.gate.load();
            e.output = s.output.load();
            e.character = s.character.load();
            e.trimStart = s.trimStart.load();
            e.trimEnd = s.trimEnd.load();
            e.attack = s.attack.load();
            e.release = s.release.load();
            e.choke = s.choke.load();
            entries.push_back (e);
        }

        const auto root = getKitsFolder();
        if (! root.createDirectory())
        {
            errorOut = "cannot create " + root.getFullPathName();
            return {};
        }
        return writeKit (root, name, entries, all, errorOut);
    }
}
