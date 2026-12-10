#include "EpSysex.h"
#include <cstdlib>
#include <cstring>

namespace pm::ep
{
    namespace
    {
        void put16 (std::vector<uint8_t>& v, int x)        { v.push_back ((uint8_t) ((x >> 8) & 0xFF)); v.push_back ((uint8_t) (x & 0xFF)); }
        void put32 (std::vector<uint8_t>& v, uint32_t x)
        {
            for (int s = 24; s >= 0; s -= 8)
                v.push_back ((uint8_t) ((x >> s) & 0xFF));
        }
    }

    std::vector<uint8_t> pack7 (const uint8_t* raw, size_t size)
    {
        std::vector<uint8_t> out;
        out.reserve (size + size / 7 + 1);

        for (size_t offset = 0; offset < size; offset += 7)
        {
            const size_t n = size - offset < 7 ? size - offset : 7;
            uint8_t flags = 0;
            for (size_t i = 0; i < n; ++i)
                if (raw[offset + i] & 0x80)
                    flags |= (uint8_t) (1u << i);

            out.push_back (flags);
            for (size_t i = 0; i < n; ++i)
                out.push_back ((uint8_t) (raw[offset + i] & 0x7F));
        }
        return out;
    }

    std::vector<uint8_t> unpack7 (const uint8_t* encoded, size_t size)
    {
        std::vector<uint8_t> out;
        out.reserve (size);
        size_t i = 0;

        while (i < size)
        {
            const uint8_t flags = encoded[i++];
            for (int bit = 0; bit < 7 && i < size; ++bit)
            {
                uint8_t b = encoded[i++];
                if (flags & (1u << bit))
                    b |= 0x80;
                out.push_back (b);
            }
        }
        return out;
    }

    std::vector<uint8_t> buildFileRequest (int requestId, const std::vector<uint8_t>& rawPayload, uint8_t product, uint8_t command)
    {
        requestId &= 0x0FFF;
        std::vector<uint8_t> f { 0xF0, 0x00, 0x20, 0x76, (uint8_t) (product & 0x7F), 0x40,
                                 (uint8_t) ((0x40 | 0x20 | ((requestId >> 7) & 0x1F)) & 0x7F),
                                 (uint8_t) (requestId & 0x7F), (uint8_t) (command & 0x7F) };
        const auto packed = pack7 (rawPayload.data(), rawPayload.size());
        f.insert (f.end(), packed.begin(), packed.end());
        f.push_back (0xF7);
        return f;
    }

    Match matchResponse (const uint8_t* d, size_t size, int requestId, int& status,
                         std::vector<uint8_t>& payload, std::string& debugText, uint8_t command)
    {
        if (size < 5 || d[0] != 0x00 || d[1] != 0x20 || d[2] != 0x76)
            return Match::none;

        if (d[4] == 0x33)    // ramka błędu / logu firmware
        {
            debugText.assign ((const char*) d + 5, size - 5);
            return Match::debugFrame;
        }

        if (size < 9 || d[4] != 0x40)    // bajt produktu dowolny (EP-133 0x33, EP-40 0x3c, ...)
            return Match::none;

        requestId &= 0x0FFF;
        if (d[5] != (uint8_t) (0x20 | ((requestId >> 7) & 0x1F)) || d[6] != (uint8_t) (requestId & 0x7F) || d[7] != command)
            return Match::none;

        status = d[8];
        payload = unpack7 (d + 9, size - 9);
        return Match::response;
    }

    int putPayloadBytes (int deviceChunkSize) noexcept
    {
        const int maxPackedBody = deviceChunkSize - 6;
        const int overhead = 8 + 2 + 1;
        if (maxPackedBody <= overhead)
            return 433;
        const int available = maxPackedBody - 1 - overhead;
        return available - available / 8 > 0 ? available - available / 8 : 1;
    }

    std::vector<uint8_t> fileInit (bool write)
    {
        std::vector<uint8_t> v { 0x01, (uint8_t) (write ? 1 : 0) };
        put32 (v, 4u * 1024u * 1024u);
        return v;
    }

    std::vector<uint8_t> listNodes (int page, int node)
    {
        std::vector<uint8_t> v { 0x04 };
        put16 (v, page);
        put16 (v, node);
        return v;
    }

    std::vector<uint8_t> metadataGet (int fid, int page, const std::string& key)
    {
        std::vector<uint8_t> v { 0x07, 0x02 };
        put16 (v, fid);
        put16 (v, page);
        if (! key.empty())
        {
            v.insert (v.end(), key.begin(), key.end());
            v.push_back (0);
        }
        return v;
    }

    std::vector<uint8_t> metadataSet (int fid, const std::string& json)
    {
        std::vector<uint8_t> v { 0x07, 0x01 };
        put16 (v, fid);
        v.insert (v.end(), json.begin(), json.end());
        v.push_back (0);
        return v;
    }

    std::vector<uint8_t> putOpen (int fid, int parent, uint32_t size, const std::string& name, uint8_t flags)
    {
        std::vector<uint8_t> v { 0x02, 0x00, flags };
        put16 (v, fid);
        put16 (v, parent);
        put32 (v, size);
        v.insert (v.end(), name.begin(), name.end());
        v.push_back (0);
        return v;
    }

    std::vector<uint8_t> putData (int page, const uint8_t* data, size_t size)
    {
        std::vector<uint8_t> v { 0x02, 0x01 };
        put16 (v, page);
        v.insert (v.end(), data, data + size);
        return v;
    }

    std::vector<uint8_t> playFile (int fid)
    {
        std::vector<uint8_t> v { 0x05, 0x01 };
        put16 (v, fid);
        return v;
    }

    std::vector<uint8_t> getOpen (int fid)
    {
        std::vector<uint8_t> v { 0x03, 0x00 };
        put16 (v, fid);
        put32 (v, 0);
        return v;
    }

    std::vector<uint8_t> getData (int page)
    {
        std::vector<uint8_t> v { 0x03, 0x01 };
        put16 (v, page);
        return v;
    }

    bool parseListPage (const std::vector<uint8_t>& p, int expectedPage, std::vector<Node>& out)
    {
        if (p.size() <= 2)
            return false;
        if (((p[0] << 8) | p[1]) != expectedPage)
            return false;

        size_t i = 2;
        while (i + 7 <= p.size())
        {
            Node n;
            n.fid = (p[i] << 8) | p[i + 1];
            n.flags = p[i + 2];
            n.size = ((uint32_t) p[i + 3] << 24) | ((uint32_t) p[i + 4] << 16) | ((uint32_t) p[i + 5] << 8) | p[i + 6];
            i += 7;
            while (i < p.size() && p[i] != 0)
                n.name.push_back ((char) p[i++]);
            ++i;
            out.push_back (n);
        }
        return true;
    }

    std::string sanitizeName (const std::string& name)
    {
        // tylko ASCII 0x20..0x7E bez cudzysłowów i ukośników; '_' i '-' jako spacja, spacje zwinięte
        std::string clean;
        for (char c : name)
        {
            const auto u = (unsigned char) c;
            if (u < 0x20 || u >= 0x7F || c == '"' || c == '\\' || c == '/')
                continue;
            if (c == '_' || c == '-')
                c = ' ';
            if (c == ' ' && (clean.empty() || clean.back() == ' '))
                continue;
            clean.push_back (c);
        }
        while (! clean.empty() && clean.back() == ' ')
            clean.pop_back();

        // Za długa nazwa (np. sample ze Splice: "TRKTRN_MMV_Snare_MEMPHIS"): najpierw odrzuć krótkie prefiksy
        // paczki pisane wielkimi literami ("TRKTRN", "MMV"), dopiero potem utnij.
        auto isPackPrefix = [] (const std::string& w)
        {
            if (w.empty() || w.size() > 6)
                return false;
            bool letter = false;    // "808" to nie prefiks
            for (char c : w)
                letter = letter || (c >= 'A' && c <= 'Z');
            if (! letter)
                return false;
            for (char c : w)
                if (! ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
                    return false;
            return true;
        };

        while (clean.size() > maxSampleNameLength)
        {
            const auto sp = clean.find (' ');
            if (sp == std::string::npos || ! isPackPrefix (clean.substr (0, sp)))
                break;
            clean.erase (0, sp + 1);
        }

        if (clean.size() > maxSampleNameLength)
            clean.resize (maxSampleNameLength);
        while (! clean.empty() && clean.back() == ' ')
            clean.pop_back();
        return clean.empty() ? std::string ("sample") : clean;
    }

    long jsonNumber (const std::string& json, const std::string& key, long fallback)
    {
        const auto k = json.find ("\"" + key + "\"");
        if (k == std::string::npos)
            return fallback;
        auto c = json.find (':', k);
        if (c == std::string::npos)
            return fallback;
        ++c;
        while (c < json.size() && (json[c] == ' ' || json[c] == '"'))
            ++c;
        char* end = nullptr;
        const long v = std::strtol (json.c_str() + c, &end, 10);
        return end == json.c_str() + c ? fallback : v;
    }

    double jsonDouble (const std::string& json, const std::string& key, double fallback)
    {
        const auto k = json.find ("\"" + key + "\"");
        if (k == std::string::npos)
            return fallback;
        auto c = json.find (':', k);
        if (c == std::string::npos)
            return fallback;
        ++c;
        while (c < json.size() && json[c] == ' ')
            ++c;
        char* end = nullptr;
        const double v = std::strtod (json.c_str() + c, &end);
        return end == json.c_str() + c ? fallback : v;
    }

    std::string jsonString (const std::string& json, const std::string& key)
    {
        const auto k = json.find ("\"" + key + "\"");
        if (k == std::string::npos)
            return {};
        auto q = json.find ('"', json.find (':', k));
        if (q == std::string::npos)
            return {};
        const auto e = json.find ('"', q + 1);
        return e == std::string::npos ? std::string() : json.substr (q + 1, e - q - 1);
    }

    float amplitudeToDb (double a) noexcept
    {
        static const double pts[][2] { { 0, -60 }, { 10, -41 }, { 21, -33 }, { 40, -22 }, { 60, -12 }, { 82, -4 },
                                       { 100, 0 }, { 130, 4 }, { 160, 5 }, { 200, 5.5 } };
        if (a <= 0.0)
            return -60.0f;
        for (size_t i = 1; i < sizeof (pts) / sizeof (pts[0]); ++i)
            if (a <= pts[i][0])
            {
                const double t = (a - pts[i - 1][0]) / (pts[i][0] - pts[i - 1][0]);
                return (float) (pts[i - 1][1] + t * (pts[i][1] - pts[i - 1][1]));
            }
        return 5.5f;
    }

    bool setProjectBpmInTar (std::vector<uint8_t>& tar, float bpm) noexcept
    {
        if (! (bpm >= 20.0f && bpm <= 400.0f))
            return false;
        size_t pos = 0;
        while (pos + 512 <= tar.size() && tar[pos] != 0)
        {
            const uint8_t* h = tar.data() + pos;
            std::string name;
            for (int i = 0; i < 100 && h[i] != 0; ++i)
                name += (char) h[i];
            size_t size = 0;
            for (int i = 124; i < 136; ++i)
                if (h[i] >= '0' && h[i] <= '7')
                    size = size * 8 + (size_t) (h[i] - '0');
            const auto slash = name.find_last_of ('/');
            const auto base = slash == std::string::npos ? name : name.substr (slash + 1);
            if (base == "settings" && h[156] != '5')
            {
                if (size < 8 || pos + 512 + 8 > tar.size())
                    return false;
                std::memcpy (tar.data() + pos + 512 + 4, &bpm, sizeof (bpm));    // x86 / ARM: little-endian
                return true;
            }
            pos += 512 + (size + 511) / 512 * 512;
        }
        return false;
    }

    int projectBpmFromTar (const std::vector<uint8_t>& tar, float& bpm) noexcept
    {
        size_t pos = 0;
        while (pos + 512 <= tar.size())
        {
            const uint8_t* h = tar.data() + pos;
            bool zero = true;
            for (int i = 0; i < 512 && zero; ++i)
                zero = h[i] == 0;
            if (zero)
                return -1;    // koniec archiwum

            std::string name;
            for (int i = 0; i < 100 && h[i] != 0; ++i)
                name += (char) h[i];
            size_t size = 0;
            for (int i = 124; i < 136; ++i)
                if (h[i] >= '0' && h[i] <= '7')
                    size = size * 8 + (size_t) (h[i] - '0');

            const auto slash = name.find_last_of ('/');
            const auto base = slash == std::string::npos ? name : name.substr (slash + 1);
            if (base == "settings" && h[156] != '5')
            {
                if (size < 8)
                    return -1;
                if (pos + 512 + 8 > tar.size())
                    return 0;
                const uint8_t* d = h + 512 + 4;
                const uint32_t bits = (uint32_t) d[0] | ((uint32_t) d[1] << 8) | ((uint32_t) d[2] << 16) | ((uint32_t) d[3] << 24);
                float v = 0.0f;
                std::memcpy (&v, &bits, sizeof (v));
                if (! (v >= 20.0f && v <= 400.0f))
                    return -1;
                bpm = v;
                return 1;
            }
            pos += 512 + (size + 511) / 512 * 512;
        }
        return 0;
    }

    int dbToAmplitude (float db) noexcept
    {
        // ta sama krzywa co amplitudeToDb, odwrotnie (rośnie monotonicznie do 200 = +5.5 dB)
        static const double pts[][2] { { 0, -60 }, { 10, -41 }, { 21, -33 }, { 40, -22 }, { 60, -12 }, { 82, -4 },
                                       { 100, 0 }, { 130, 4 }, { 160, 5 }, { 200, 5.5 } };
        if (db <= -60.0f)
            return 0;
        for (size_t i = 1; i < sizeof (pts) / sizeof (pts[0]); ++i)
            if (db <= pts[i][1])
            {
                const double t = ((double) db - pts[i - 1][1]) / (pts[i][1] - pts[i - 1][1]);
                return (int) (pts[i - 1][0] + t * (pts[i][0] - pts[i - 1][0]) + 0.5);
            }
        return 200;
    }
}