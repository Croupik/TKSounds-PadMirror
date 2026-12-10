#include <juce_core/juce_core.h>
#include "Core/EpSysex.h"

class EpSysexTests : public juce::UnitTest
{
public:
    EpSysexTests() : UnitTest ("Device SysEx (file protocol)", "PadMirror") {}

    void runTest() override
    {
        using namespace pm::ep;

        beginTest ("packed7: przykład z opisu protokołu i odwracalność");
        {
            const uint8_t raw[] { 0x07, 0xD0, 0x00, 0x2C };
            const auto enc = pack7 (raw, 4);
            expect (enc == std::vector<uint8_t> { 0x02, 0x07, 0x50, 0x00, 0x2C });

            juce::Random rnd (7);
            std::vector<uint8_t> data (1000);
            for (auto& b : data)
                b = (uint8_t) rnd.nextInt (256);
            const auto e = pack7 (data.data(), data.size());
            for (auto b : e)
                expect (b < 0x80);
            expect (unpack7 (e.data(), e.size()) == data);
        }

        beginTest ("ramka żądania i dopasowanie odpowiedzi");
        {
            const auto f = buildFileRequest (0x301, fileInit (true));
            expectEquals ((int) f.front(), 0xF0);
            expectEquals ((int) f.back(), 0xF7);
            expectEquals ((int) f[4], 0x33);
            expectEquals ((int) f[6], 0x60 | (0x301 >> 7));
            expectEquals ((int) f[7], 0x301 & 0x7F);
            expectEquals ((int) f[8], 0x05);

            // odpowiedź: status poza packed7
            const uint8_t body[] { 0x01, 0x00, 0x00, 0x02, 0x00 };
            const auto packed = pack7 (body, sizeof (body));
            std::vector<uint8_t> resp { 0x00, 0x20, 0x76, 0x33, 0x40, (uint8_t) (0x20 | (0x301 >> 7)), 0x301 & 0x7F, 0x05, 0x00 };
            resp.insert (resp.end(), packed.begin(), packed.end());

            int status = -1;
            std::vector<uint8_t> payload;
            std::string debug;
            expect (matchResponse (resp.data(), resp.size(), 0x301, status, payload, debug) == Match::response);
            expectEquals (status, 0);
            expect (payload == std::vector<uint8_t> (body, body + sizeof (body)));
            expect (matchResponse (resp.data(), resp.size(), 0x302, status, payload, debug) == Match::none);

            const std::vector<uint8_t> dbg { 0x00, 0x20, 0x76, 0x33, 0x33, 'e', 'r', 'r' };
            expect (matchResponse (dbg.data(), dbg.size(), 0x301, status, payload, debug) == Match::debugFrame);
            expect (debug == "err");
        }

        beginTest ("numery padów i fid (sprawdzone na urządzeniu: D '9' w P4 = 6503)");
        {
            expectEquals (sysexPadNumber (0), 10);   // "."
            expectEquals (sysexPadNumber (1), 11);   // "0"
            expectEquals (sysexPadNumber (2), 12);   // ENTER
            expectEquals (sysexPadNumber (3), 7);    // "1"
            expectEquals (sysexPadNumber (9), 1);    // "7"
            expectEquals (sysexPadNumber (11), 3);   // "9"
            expectEquals (projectFid (4), 6000);
            expectEquals (padFid (6000, 47), 6503);
            expectEquals (padFid (3000, 0), 3210);
        }

        beginTest ("lista węzłów, nazwa, JSON");
        {
            std::vector<uint8_t> page { 0x00, 0x00, 0x00, 0x01, 0x1d, 0x00, 0x00, 0xAF, 0x18, '0', '0', '1', 0,
                                        0x03, 0xDE, 0x1d, 0x00, 0x01, 0x6E, 0x36, 'x', 0 };
            std::vector<Node> nodes;
            expect (parseListPage (page, 0, nodes));
            expectEquals ((int) nodes.size(), 2);
            expectEquals (nodes[0].fid, 1);
            expectEquals ((int) nodes[0].size, 44824);
            expectEquals (nodes[1].fid, 990);
            expect (! parseListPage ({ 0x00, 0x01 }, 1, nodes));

            expect (sanitizeName ("kick \"909\" / ąę très long name here") == "kick 909 trs lon");
            expect (sanitizeName ("TRKTRN_MMV_Snare_MEMPHIS") == "Snare MEMPHIS");
            expect (sanitizeName ("TRKTRN_MMV_808_Bass_IN_THE_TRUNK_G#") == "808 Bass IN THE");
            expect (sanitizeName ("___") == "sample");
            for (auto* n : { "TRKTRN_MMV_Open_Hat_Gun_Cocked", "a very long sample name with many words" })
                expect (sanitizeName (n).size() <= maxSampleNameLength);
            expectEquals ((int) jsonNumber ("{\"active\":6000}", "active", -1), 6000);
            expectEquals ((int) jsonNumber ("{\"sym\":0}", "active", -1), -1);
            expectEquals (putPayloadBytes (512), 433);
        }

        beginTest ("project tempo from the project tar");
        {
            auto member = [] (std::vector<uint8_t>& tar, const std::string& fileName, const std::vector<uint8_t>& data)
            {
                std::vector<uint8_t> h (512, 0);
                std::copy (fileName.begin(), fileName.end(), h.begin());
                char octBuf[16];
                std::snprintf (octBuf, sizeof (octBuf), "%011o", (unsigned) data.size());
                const std::string oct (octBuf);
                std::copy (oct.begin(), oct.end(), h.begin() + 124);
                h[156] = '0';
                tar.insert (tar.end(), h.begin(), h.end());
                auto d = data;
                d.resize ((d.size() + 511) / 512 * 512, 0);
                tar.insert (tar.end(), d.begin(), d.end());
            };
            std::vector<uint8_t> settings (222, 0);
            const float tempo = 92.5f;
            std::memcpy (settings.data() + 4, &tempo, 4);

            std::vector<uint8_t> tar;
            member (tar, "pads/a/p01", std::vector<uint8_t> (700, 1));
            member (tar, "patterns/a01", std::vector<uint8_t> (40, 2));
            member (tar, "settings", settings);
            tar.resize (tar.size() + 1024, 0);

            float bpm = 0.0f;
            expectEquals (projectBpmFromTar (tar, bpm), 1);
            expectEquals (bpm, 92.5f);

            // zapis tempa w TAR-ze
            auto changed = tar;
            expect (setProjectBpmInTar (changed, 123.0f));
            expectEquals (projectBpmFromTar (changed, bpm), 1);
            expectEquals (bpm, 123.0f);
            expect (! setProjectBpmInTar (changed, 5.0f));
            expectEquals ((int) changed.size(), (int) tar.size());

            // tylko początek pliku: potrzeba więcej danych
            std::vector<uint8_t> part (tar.begin(), tar.begin() + 1536 + 512);
            expectEquals (projectBpmFromTar (part, bpm), 0);

            // bez pliku settings -> -1 na końcu archiwum
            std::vector<uint8_t> none;
            member (none, "pads/a/p01", std::vector<uint8_t> (10, 1));
            none.resize (none.size() + 1024, 0);
            expectEquals (projectBpmFromTar (none, bpm), -1);
        }

        beginTest ("gain dB <-> sound.amplitude");
        {
            expectEquals (dbToAmplitude (0.0f), 100);
            expectEquals (dbToAmplitude (-90.0f), 0);
            expectEquals (dbToAmplitude (12.0f), 200);
            for (int a : { 10, 25, 50, 75, 100, 120, 150 })
                expect (std::abs (dbToAmplitude (amplitudeToDb (a)) - a) <= 1, juce::String (a));
        }
    }
};

static EpSysexTests epSysexTests;
