#include "EpPatternIO.h"
#include "Core/EpSysex.h"
#include "Core/PadMap.h"

namespace pm::ep
{
    bool parseProject (const std::vector<uint8_t>& tar, int number, ProjectView& out)
    {
        out = {};
        out.number = number;
        std::vector<TarMember> members;
        if (tar.empty() || ! readTar (tar, members))
            return false;

        float bpm = 0.0f;
        if (projectBpmFromTar (tar, bpm) == 1)
            out.bpm = bpm;

        for (const auto& m : members)
        {
            Pattern p;
            if (m.type != '5' && parsePattern (m, p))
                out.patterns.push_back (std::move (p));
            else if (m.name == "scenes")
                out.hasSong = parseScenes (m.data, out.song);
        }
        std::sort (out.patterns.begin(), out.patterns.end(), [] (const Pattern& a, const Pattern& b)
                   { return a.group != b.group ? a.group < b.group : a.number < b.number; });
        return true;
    }

    juce::File patternMidiFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("TKSounds").getChildFile ("PadMirror").getChildFile ("Patterns");
    }

    namespace
    {
        juce::File writeBytes (const juce::String& name, const std::vector<uint8_t>& bytes)
        {
            auto folder = patternMidiFolder();
            if (! folder.createDirectory())
                return {};
            auto file = folder.getChildFile (name);
            return file.replaceWithData (bytes.data(), bytes.size()) ? file : juce::File();
        }

        juce::String projectPrefix (const ProjectView& p)
        {
            return "ep p" + juce::String (p.number) + " ";
        }
    }

    juce::String describePattern (const Pattern& p)
    {
        int notes = 0, automation = 0;
        for (auto& e : p.events)
            (e.type == 0 ? notes : automation)++;
        return juce::String::charToString ((juce::juce_wchar) groupLetter (p.group)) + juce::String (p.number).paddedLeft ('0', 2)
               + "  " + juce::String (p.bars) + (p.bars == 1 ? " bar  " : " bars  ") + juce::String (notes) + " notes"
               + (automation > 0 ? "  (+" + juce::String (automation) + " fader steps)" : juce::String());
    }

    juce::File writePatternMidi (const ProjectView& project, const Pattern& pattern)
    {
        const auto name = projectPrefix (project) + juce::String::charToString ((juce::juce_wchar) groupLetter (pattern.group))
                          + juce::String (pattern.number).paddedLeft ('0', 2);
        const auto bytes = patternsToMidi ({ &pattern }, pattern.bars * ticksPerBar, project.bpm, name.toStdString());
        return writeBytes (name + ".mid", bytes);
    }

    juce::File writeSongMidi (const ProjectView& project, int& scenes)
    {
        const auto bytes = songToMidi (project.song, project.patterns, project.bpm, scenes);
        return scenes > 0 ? writeBytes (projectPrefix (project) + "song.mid", bytes) : juce::File();
    }

    std::vector<Pattern> midiToPatterns (const juce::File& file, const std::vector<TarMember>& members, juce::String& report)
    {
        std::vector<Pattern> out;
        juce::FileInputStream in (file);
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in))
        {
            report = "not a midi file";
            return out;
        }

        // czas w tickach 96 PPQN (plik z innym PPQ albo w SMPTE -> sekundy przy 120 BPM)
        const short format = mf.getTimeFormat();
        juce::MidiMessageSequence all;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            all.addSequence (*mf.getTrack (t), 0.0);
        all.updateMatchedPairs();
        auto toTicks = [format] (double t)
        {
            return format > 0 ? (int) std::lround (t * ticksPerQuarter / format) : (int) std::lround (t * 2.0 * ticksPerQuarter);
        };

        std::array<Pattern, numGroups> byGroup {};
        std::array<int, numGroups> lastTick {};
        int outside = 0;
        for (int i = 0; i < all.getNumEvents(); ++i)
        {
            auto* e = all.getEventPointer (i);
            if (e->message.isController())
            {
                // automatyka fadera: CC 102..113 na kanale 1..4 = grupa A..D (jak w eksporcie)
                const int param = e->message.getControllerNumber() - faderFirstCc;
                const int g = e->message.getChannel() - 1;
                if (param < 0 || param >= numFaderParams || g < 0 || g >= numGroups)
                    continue;
                PatternEvent ev;
                ev.tick = juce::jmax (0, toTicks (e->message.getTimeStamp()) / automationStepTicks * automationStepTicks);
                ev.pad = padFromGroupIndex (g, 0);
                ev.type = 1;
                ev.note = param;
                ev.velocity = 0;
                ev.duration = faderCcToValue (e->message.getControllerValue());
                auto& list = byGroup[(size_t) g].events;
                // gęste krzywe z DAW-a: jeden krok na 6 ticków i parametr, bez powtórzeń tej samej wartości
                bool replaced = false, same = false;
                for (auto it = list.rbegin(); it != list.rend(); ++it)
                    if (it->type == 1 && it->note == param)
                    {
                        if (it->tick == ev.tick) { it->duration = ev.duration; replaced = true; }
                        else same = it->duration == ev.duration;
                        break;
                    }
                if (! replaced && ! same)
                    list.push_back (ev);
                lastTick[(size_t) g] = juce::jmax (lastTick[(size_t) g], ev.tick + 1);
                continue;
            }
            if (! e->message.isNoteOn())
                continue;
            const int pad = padForNote (e->message.getNoteNumber());
            if (pad < 0)
            {
                ++outside;
                continue;
            }
            const int tick = toTicks (e->message.getTimeStamp());
            const int off = e->noteOffObject != nullptr ? toTicks (e->noteOffObject->message.getTimeStamp()) : tick + 24;
            PatternEvent ev;
            ev.tick = tick;
            ev.pad = pad;
            ev.type = 0;
            ev.note = patternNoteUnison;
            ev.velocity = juce::jlimit (1, 127, (int) e->message.getVelocity());
            ev.duration = juce::jlimit (1, 65535, off - tick);
            const int g = groupOfPad (pad);
            byGroup[(size_t) g].events.push_back (ev);
            lastTick[(size_t) g] = juce::jmax (lastTick[(size_t) g], tick + 1);
        }

        juce::StringArray made;
        for (int g = 0; g < numGroups; ++g)
        {
            auto& p = byGroup[(size_t) g];
            if (p.events.empty())
                continue;
            p.group = g;
            p.number = firstFreePatternNumber (members, g);
            if (p.number == 0)
            {
                made.add ("group " + juce::String::charToString ((juce::juce_wchar) groupLetter (g)) + " full");
                continue;
            }
            p.bars = juce::jlimit (1, 99, (lastTick[(size_t) g] + ticksPerBar - 1) / ticksPerBar);
            std::stable_sort (p.events.begin(), p.events.end(), [] (const PatternEvent& a, const PatternEvent& b) { return a.tick < b.tick; });
            // pattern mieści 255 zdarzeń: najpierw rzednieje automatyka (co drugi krok), nuty na końcu
            bool thinned = false;
            while (p.events.size() > 255)
            {
                std::vector<PatternEvent> kept;
                int k = 0;
                for (auto& ev : p.events)
                    if (ev.type != 1 || (k++ % 2) == 0)
                        kept.push_back (ev);
                if (kept.size() == p.events.size())
                {
                    p.events.resize (255);
                    break;
                }
                p.events = std::move (kept);
                thinned = true;
            }
            made.add (describePattern (p) + (thinned ? " (fader steps thinned)" : juce::String()));
            out.push_back (p);
        }

        report = made.joinIntoString (", ");
        if (outside > 0)
            report << " (" << outside << " notes outside pads 36-83 skipped)";
        if (out.empty() && report.isEmpty())
            report = "no notes for pads (midi notes 36-83) and no fader cc (102-113, channels 1-4)";
        return out;
    }
}
