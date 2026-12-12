#include "EpProject.h"
#include "PadMap.h"
#include "EpSysex.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pm::ep
{
    namespace
    {
        size_t octal (const uint8_t* p, int n)
        {
            size_t v = 0;
            for (int i = 0; i < n; ++i)
                if (p[i] >= '0' && p[i] <= '7')
                    v = v * 8 + (size_t) (p[i] - '0');
            return v;
        }

        void putOctal (uint8_t* p, int n, size_t value)
        {
            // jak w plikach urządzenia: najkrótszy zapis ósemkowy zakończony NUL, reszta pola zerami;
            // rozmiar 0 = całe pole zerami
            std::memset (p, 0, (size_t) n);
            if (value == 0)
                return;
            char buf[24];
            const int len = std::snprintf (buf, sizeof (buf), "%llo", (unsigned long long) value);
            std::memcpy (p, buf, (size_t) std::min (len, n - 1));
        }

        void fixChecksum (std::vector<uint8_t>& h)
        {
            // suma liczona z polem jako 8 spacji; zapis jak w urządzeniu: najkrótszy ósemkowy + NUL, dalej spacje
            std::memset (h.data() + 148, ' ', 8);
            unsigned sum = 0;
            for (auto b : h)
                sum += b;
            char buf[16];
            const int len = std::snprintf (buf, sizeof (buf), "%o", sum);
            std::memcpy (h.data() + 148, buf, (size_t) std::min (len, 6));
            h[148 + (size_t) std::min (len, 6)] = 0;
        }

        uint16_t le16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }
        void putLe16 (uint8_t* p, int v) { p[0] = (uint8_t) (v & 0xFF); p[1] = (uint8_t) ((v >> 8) & 0xFF); }

        void writeVarLen (std::vector<uint8_t>& out, uint32_t v)
        {
            uint8_t buf[5];
            int n = 0;
            buf[n++] = (uint8_t) (v & 0x7F);
            while ((v >>= 7) > 0)
                buf[n++] = (uint8_t) (0x80 | (v & 0x7F));
            while (n > 0)
                out.push_back (buf[--n]);
        }

        void put32be (std::vector<uint8_t>& out, uint32_t v)
        {
            for (int s = 24; s >= 0; s -= 8)
                out.push_back ((uint8_t) ((v >> s) & 0xFF));
        }

        struct MidiEvent { int tick; int order; uint8_t a, b, c; };

        std::vector<uint8_t> buildMidiFile (std::vector<MidiEvent> events, int endTick, float bpm, const std::string& name)
        {
            std::stable_sort (events.begin(), events.end(), [] (const MidiEvent& x, const MidiEvent& y)
                              { return x.tick != y.tick ? x.tick < y.tick : x.order < y.order; });

            std::vector<uint8_t> track;
            // nazwa ścieżki + tempo
            track.push_back (0);
            track.push_back (0xFF); track.push_back (0x03);
            writeVarLen (track, (uint32_t) name.size());
            track.insert (track.end(), name.begin(), name.end());
            const uint32_t usPerQuarter = (uint32_t) (60000000.0 / (bpm >= 20.0f && bpm <= 400.0f ? bpm : 120.0f));
            track.push_back (0);
            track.push_back (0xFF); track.push_back (0x51); track.push_back (0x03);
            track.push_back ((uint8_t) (usPerQuarter >> 16)); track.push_back ((uint8_t) (usPerQuarter >> 8)); track.push_back ((uint8_t) usPerQuarter);

            int last = 0;
            for (const auto& e : events)
            {
                writeVarLen (track, (uint32_t) std::max (0, e.tick - last));
                last = std::max (last, e.tick);
                track.push_back (e.a); track.push_back (e.b); track.push_back (e.c);
            }
            writeVarLen (track, (uint32_t) std::max (0, endTick - last));
            track.push_back (0xFF); track.push_back (0x2F); track.push_back (0x00);

            std::vector<uint8_t> f { 'M', 'T', 'h', 'd' };
            put32be (f, 6);
            f.push_back (0); f.push_back (0);                       // typ 0
            f.push_back (0); f.push_back (1);                       // 1 ścieżka
            f.push_back (0); f.push_back ((uint8_t) ticksPerQuarter);
            f.push_back ('M'); f.push_back ('T'); f.push_back ('r'); f.push_back ('k');
            put32be (f, (uint32_t) track.size());
            f.insert (f.end(), track.begin(), track.end());
            return f;
        }

        void addPatternNotes (std::vector<MidiEvent>& out, const Pattern& p, int offset, int endTick)
        {
            for (const auto& e : p.events)
            {
                if (e.type != 0 || ! isValidPad (e.pad))
                    continue;
                const int on = offset + e.tick;
                if (on >= endTick)
                    continue;
                const int note = noteForPad (e.pad);
                // nuta kończy się najpóźniej przy następnym uderzeniu tego samego pada (inaczej DAW scala / gubi nuty)
                int next = endTick;
                for (const auto& n : p.events)
                    if (n.type == 0 && n.pad == e.pad && offset + n.tick > on)
                        next = std::min (next, offset + n.tick);
                const int off = std::min (next, on + std::max (1, e.duration));
                out.push_back ({ on, 1, 0x90, (uint8_t) note, (uint8_t) std::clamp (e.velocity, 1, 127) });
                out.push_back ({ off, 0, 0x80, (uint8_t) note, 0 });
            }

            // automatyka faderów grupy: CC na kanale grupy, przed nutą w tym samym ticku
            for (const auto& e : p.events)
            {
                if (e.type != 1 || e.note < 0 || e.note >= numFaderParams)
                    continue;
                const int at = offset + e.tick;
                if (at >= endTick)
                    continue;
                out.push_back ({ at, -1, (uint8_t) (0xB0 | (p.group & 0x03)), (uint8_t) (faderFirstCc + e.note),
                                 (uint8_t) faderValueToCc (e.duration) });
            }
        }
    }

    //==============================================================================================
    const char* faderParamName (int param) noexcept
    {
        static const char* names[numFaderParams] = { "lvl", "ptc", "tim", "lpf", "hpf", "fx", "atk", "rel", "pan", "tune", "vel", "mod" };
        return param >= 0 && param < numFaderParams ? names[param] : "?";
    }

    bool readTar (const std::vector<uint8_t>& tar, std::vector<TarMember>& out)
    {
        out.clear();
        size_t pos = 0;
        while (pos + 512 <= tar.size())
        {
            const uint8_t* h = tar.data() + pos;
            if (h[0] == 0)
                return true;    // koniec archiwum
            TarMember m;
            for (int i = 0; i < 100 && h[i] != 0; ++i)
                m.name += (char) h[i];
            m.type = h[156] == 0 ? '0' : (char) h[156];
            m.header.assign (h, h + 512);
            const size_t size = octal (h + 124, 12);
            if (pos + 512 + size > tar.size())
                return false;
            m.data.assign (h + 512, h + 512 + size);
            out.push_back (std::move (m));
            pos += 512 + (size + 511) / 512 * 512;
        }
        return true;
    }

    std::vector<uint8_t> writeTar (const std::vector<TarMember>& members)
    {
        std::vector<uint8_t> out;
        for (const auto& m : members)
        {
            auto h = m.header;
            h.resize (512, 0);
            putOctal (h.data() + 124, 12, m.data.size());
            fixChecksum (h);
            out.insert (out.end(), h.begin(), h.end());
            out.insert (out.end(), m.data.begin(), m.data.end());
            out.resize ((out.size() + 511) / 512 * 512, 0);
        }
        out.resize (out.size() + 1024, 0);
        return out;
    }

    std::vector<uint8_t> makeTarHeader (const std::vector<uint8_t>& like, const std::string& name, char type)
    {
        std::vector<uint8_t> h = like;
        h.resize (512, 0);
        std::memset (h.data(), 0, 100);
        std::memcpy (h.data(), name.data(), std::min<size_t> (99, name.size()));
        h[156] = (uint8_t) type;
        fixChecksum (h);
        return h;
    }

    //==============================================================================================
    bool parsePatternName (const std::string& name, int& group, int& number)
    {
        const std::string prefix = "patterns/";
        if (name.rfind (prefix, 0) != 0 || name.size() < prefix.size() + 2)
            return false;
        const char g = name[prefix.size()];
        if (g < 'a' || g > 'd')
            return false;
        const auto digits = name.substr (prefix.size() + 1);
        if (digits.empty() || digits.size() > 2 || ! std::all_of (digits.begin(), digits.end(), [] (char c) { return c >= '0' && c <= '9'; }))
            return false;
        group = g - 'a';
        number = std::stoi (digits);
        return number >= 1 && number <= 99;
    }

    std::string patternName (int group, int number)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "patterns/%c%02d", (char) ('a' + group), number);
        return buf;
    }

    int indexFromSysexPadNumber (int number) noexcept
    {
        for (int i = 0; i < padsPerGroup; ++i)
            if (sysexPadNumber (i) == number)
                return i;
        return -1;
    }

    bool parsePattern (const TarMember& m, Pattern& out)
    {
        if (! parsePatternName (m.name, out.group, out.number) || m.data.size() < 4)
            return false;
        const auto& d = m.data;
        out.bars = std::max (1, (int) d[1]);
        out.events.clear();
        // OS 2.6.1 (zrzut z urządzenia 2026-12-12), liczba zdarzeń w bajcie 2, zdarzenia różnej długości:
        //   nuta 7 B:       tick u16, (pad-1)<<3 | 0, nuta, velocity, długość u16
        //   automatyka 6 B: tick u16, 0x01, parametr fadera, wartość u16 (bez bajtu velocity)
        const size_t count = d[2];
        size_t pos = 4;
        while (out.events.size() < count && pos + 3 <= d.size())
        {
            const uint8_t* e = d.data() + pos;
            const int type = e[2] & 0x07;
            const size_t size = type == 1 ? automationEventBytes : eventBytes;
            if (pos + size > d.size())
                break;
            PatternEvent ev;
            ev.tick = le16 (e);
            ev.type = type;
            const int index = indexFromSysexPadNumber (((e[2] >> 3) & 0x1F) + 1);
            ev.pad = index < 0 ? -1 : padFromGroupIndex (out.group, index);
            ev.note = e[3];
            if (type == 1)
            {
                ev.velocity = 0;
                ev.duration = le16 (e + 4);
            }
            else
            {
                ev.velocity = e[4];
                ev.duration = le16 (e + 5);
            }
            out.events.push_back (ev);
            pos += size;
        }
        return true;
    }

    std::vector<uint8_t> buildPattern (const Pattern& p)
    {
        auto events = p.events;
        std::stable_sort (events.begin(), events.end(), [] (const PatternEvent& a, const PatternEvent& b) { return a.tick < b.tick; });
        events.erase (std::remove_if (events.begin(), events.end(), [&] (const PatternEvent& e)
                                      { return ! isValidPad (e.pad) || groupOfPad (e.pad) != p.group
                                               || e.tick < 0 || e.tick >= p.bars * ticksPerBar; }),
                      events.end());
        if (events.size() > 255)
            events.resize (255);

        // nagłówek jak w patternach zapisanych przez urządzenie (OS 2.6.1): 01, takty, liczba zdarzeń, 00
        std::vector<uint8_t> d { 1, (uint8_t) std::clamp (p.bars, 1, 99), (uint8_t) events.size(), 0 };
        for (const auto& e : events)
        {
            uint8_t b[eventBytes] {};
            putLe16 (b, e.tick);
            if (e.type == 1)
            {
                // automatyka 6 B: bez numeru pada (dotyczy grupy), bajt 3 = parametr fadera, wartość u16
                b[2] = 0x01;
                b[3] = (uint8_t) std::clamp (e.note, 0, numFaderParams - 1);
                putLe16 (b + 4, std::clamp (e.duration, 0, 32767));
                d.insert (d.end(), b, b + automationEventBytes);
                continue;
            }
            else
            {
                b[2] = (uint8_t) (((sysexPadNumber (indexInGroup (e.pad)) - 1) << 3) | (e.type & 0x07));
                b[3] = (uint8_t) std::clamp (e.note, 0, 127);
                b[4] = (uint8_t) std::clamp (e.velocity, 1, 127);
            }
            putLe16 (b + 5, std::clamp (e.duration, 1, 65535));
            d.insert (d.end(), b, b + eventBytes);
        }
        return d;
    }

    //==============================================================================================
    bool parseScenes (const std::vector<uint8_t>& d, Song& out)
    {
        if (d.size() < 7 + 99 * 6 + 12)
            return false;
        out.scenes.clear();
        for (int i = 0; i < 99; ++i)
        {
            const uint8_t* c = d.data() + 7 + i * 6;
            Scene s;
            for (int g = 0; g < 4; ++g)
                s.patterns[(size_t) g] = c[g];
            s.numerator = c[4] > 0 ? c[4] : 4;
            s.denominator = c[5] > 0 ? c[5] : 4;
            out.scenes.push_back (s);
        }
        const uint8_t* t = d.data() + 7 + 99 * 6;
        const size_t trailer = d.size() - (7 + 99 * 6);
        out.cursor = std::clamp ((int) t[3], 1, 99);
        out.order.clear();
        const int length = trailer > 11 ? t[11] : 0;
        for (int i = 0; i < length && (size_t) (12 + i) < trailer; ++i)
            if (t[12 + i] >= 1 && t[12 + i] <= 99)
                out.order.push_back (t[12 + i]);
        return true;
    }

    int barTicks (int numerator, int denominator) noexcept
    {
        if (numerator < 1 || denominator < 1)
            return ticksPerBar;
        return std::max (1, ticksPerQuarter * 4 * numerator / denominator);
    }

    //==============================================================================================
    std::vector<uint8_t> patternsToMidi (const std::vector<const Pattern*>& patterns, int lengthTicks, float bpm, const std::string& trackName)
    {
        std::vector<MidiEvent> events;
        for (auto* p : patterns)
            if (p != nullptr)
            {
                const int len = p->bars * ticksPerBar;
                for (int offset = 0; offset < lengthTicks; offset += len)
                    addPatternNotes (events, *p, offset, std::min (lengthTicks, offset + len));
            }
        return buildMidiFile (std::move (events), lengthTicks, bpm, trackName);
    }

    std::vector<uint8_t> songToMidi (const Song& song, const std::vector<Pattern>& patterns, float bpm, int& outScenes)
    {
        auto find = [&] (int group, int number) -> const Pattern*
        {
            for (auto& p : patterns)
                if (p.group == group && p.number == number)
                    return &p;
            return nullptr;
        };

        std::vector<int> order = song.order;
        if (order.empty())
            order.push_back (song.cursor);

        std::vector<MidiEvent> events;
        int position = 0;
        outScenes = 0;
        for (int sceneNumber : order)
        {
            if (sceneNumber < 1 || sceneNumber > (int) song.scenes.size())
                continue;
            const auto& s = song.scenes[(size_t) sceneNumber - 1];
            int length = 0;
            for (int g = 0; g < 4; ++g)
                if (auto* p = find (g, s.patterns[(size_t) g]))
                    length = std::max (length, p->bars * barTicks (s.numerator, s.denominator));
            if (length == 0)
                continue;
            for (int g = 0; g < 4; ++g)
                if (auto* p = find (g, s.patterns[(size_t) g]))
                {
                    const int len = p->bars * barTicks (s.numerator, s.denominator);
                    for (int offset = 0; offset < length; offset += len)
                        addPatternNotes (events, *p, position + offset, position + std::min (length, offset + len));
                }
            position += length;
            ++outScenes;
        }
        return buildMidiFile (std::move (events), position, bpm, "ep song");
    }
}

namespace pm::ep
{
    int firstFreePatternNumber (const std::vector<TarMember>& members, int group)
    {
        std::array<bool, 100> used {};
        for (const auto& m : members)
        {
            int g = 0, n = 0;
            if (parsePatternName (m.name, g, n) && g == group)
                used[(size_t) n] = true;
        }
        for (int n = 1; n <= 99; ++n)
            if (! used[(size_t) n])
                return n;
        return 0;
    }

    bool putPatternsInTar (std::vector<uint8_t>& tar, const std::vector<Pattern>& patterns)
    {
        std::vector<TarMember> members;
        if (! readTar (tar, members))
            return false;

        const auto dir = std::find_if (members.begin(), members.end(), [] (const TarMember& m)
                                       { return m.type == '5' && (m.name == "patterns" || m.name == "patterns/"); });
        if (dir == members.end())
            return false;

        // wzór nagłówka pliku: istniejący pattern albo dowolny plik
        std::vector<uint8_t> like;
        for (const auto& m : members)
            if (m.type != '5' && (like.empty() || m.name.rfind ("patterns/", 0) == 0))
                like = m.header;
        if (like.empty())
            like = dir->header;

        for (const auto& p : patterns)
        {
            const auto name = patternName (p.group, p.number);
            auto existing = std::find_if (members.begin(), members.end(), [&] (const TarMember& m) { return m.name == name; });
            if (existing != members.end())
            {
                existing->data = buildPattern (p);
                continue;
            }

            TarMember m;
            m.name = name;
            m.type = '0';
            m.header = makeTarHeader (like, name, '0');
            m.data = buildPattern (p);

            // za katalogiem patterns: przed pierwszym patternem o większej nazwie albo za ostatnim patternem
            auto at = std::find_if (members.begin(), members.end(), [] (const TarMember& x)
                                    { return x.type == '5' && (x.name == "patterns" || x.name == "patterns/"); });
            ++at;
            while (at != members.end() && at->name.rfind ("patterns/", 0) == 0 && at->name < name)
                ++at;
            members.insert (at, std::move (m));
        }

        tar = writeTar (members);
        return true;
    }
}
