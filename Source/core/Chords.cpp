#include "Chords.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace imp
{
namespace
{
std::string trim (const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace ((unsigned char) s[a]))
        ++a;
    while (b > a && std::isspace ((unsigned char) s[b - 1]))
        --b;
    return s.substr (a, b - a);
}

void replaceAll (std::string& s, const std::string& from, const std::string& to)
{
    for (size_t p = s.find (from); p != std::string::npos; p = s.find (from, p + to.size()))
        s.replace (p, from.size(), to);
}

bool startsWith (const std::string& s, size_t pos, const char* t)
{
    const size_t n = std::char_traits<char>::length (t);
    return s.compare (pos, n, t) == 0;
}

// Reads a note name at `pos` (A-G or a-g, then # / b accidentals). Returns -1 if none.
int readNoteName (const std::string& s, size_t& pos)
{
    if (pos >= s.size())
        return -1;
    static const int base[] { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
    const char c = s[pos];
    int pc;
    if (c >= 'A' && c <= 'G')
        pc = base[c - 'A'];
    else if (c >= 'a' && c <= 'g')
        pc = base[c - 'a'];
    else
        return -1;
    ++pos;
    // Accidentals. A 'b' directly after the root is a flat ("Bb", "Eb7"); "bb" is a double flat.
    for (int k = 0; k < 2 && pos < s.size(); ++k)
    {
        if (s[pos] == '#')
            ++pc, ++pos;
        else if (s[pos] == 'b')
            --pc, ++pos;
        else
            break;
    }
    return pitchClass (pc);
}
} // namespace

std::vector<int> chordPitchClasses (const Chord& c)
{
    std::vector<int> out { pitchClass (c.root) };
    for (int i : c.intervals)
    {
        const int pc = pitchClass (c.root + i);
        if (std::find (out.begin(), out.end(), pc) == out.end())
            out.push_back (pc);
    }
    return out;
}

bool parseChordSymbol (const std::string& textIn, ChordSymbol& out)
{
    std::string s = trim (textIn);
    if (s.empty())
        return false;
    const std::string original = s;
    // Unicode and shorthand spellings.
    replaceAll (s, "\xe2\x99\xaf", "#");     // sharp sign
    replaceAll (s, "\xe2\x99\xad", "b");     // flat sign
    replaceAll (s, "\xe2\x88\x86", "maj");   // increment sign used as triangle
    replaceAll (s, "\xce\x94", "maj");       // Greek capital delta
    replaceAll (s, "\xe2\x96\xb3", "maj");   // white up-pointing triangle
    replaceAll (s, "^", "maj");
    replaceAll (s, "\xc3\xb8" "7", "m7b5");  // o-slash 7
    replaceAll (s, "\xc3\xb8", "m7b5");      // o-slash
    replaceAll (s, "\xc2\xb0", "dim");       // degree sign
    replaceAll (s, "\xe2\x88\x92", "-");     // minus sign
    replaceAll (s, " ", "");

    size_t pos = 0;
    const int root = readNoteName (s, pos);
    if (root < 0)
        return false;

    std::string suffix = s.substr (pos);
    int bass = -1;
    // Slash bass: "/" followed by a note name ("6/9" is not a slash chord).
    for (size_t k = suffix.size(); k-- > 0;)
        if (suffix[k] == '/')
        {
            size_t bp = k + 1;
            const int b = readNoteName (suffix, bp);
            if (b >= 0 && bp == suffix.size())
            {
                bass = b;
                suffix = suffix.substr (0, k);
            }
            break;
        }

    bool minor = false, dim = false, aug = false, majFlag = false, power = false, alt = false, noThird = false, noFifth = false;
    int sus = 0;         // 2 or 4
    int mainNumber = 0;  // 6, 69, 7, 9, 11, 13
    int fifthAlt = 0;    // -1 b5, +1 #5
    std::set<int> adds;  // compound intervals
    std::set<int> alters; // altered extensions (13 = b9, 15 = #9, 18 = #11, 20 = b13)
    bool qualityDone = false;

    if (suffix == "5")
        power = true;
    else
    {
        size_t p = 0;
        auto readNumber = [&suffix, &p]() -> int {
            if (startsWith (suffix, p, "6/9")) { p += 3; return 69; }
            if (startsWith (suffix, p, "69")) { p += 2; return 69; }
            for (const char* n : { "13", "11", "9", "7", "6", "5", "4", "2" })
                if (startsWith (suffix, p, n))
                {
                    p += std::char_traits<char>::length (n);
                    return std::atoi (n);
                }
            return 0;
        };
        while (p < suffix.size())
        {
            const char c = suffix[p];
            if (c == '(' || c == ')' || c == ',' || c == '.')
            {
                ++p;
                continue;
            }
            if (! qualityDone)
            {
                if (startsWith (suffix, p, "minmaj") || startsWith (suffix, p, "minMaj")) { minor = true; majFlag = true; p += 6; qualityDone = true; continue; }
                if (startsWith (suffix, p, "mmaj") || startsWith (suffix, p, "mMaj") || startsWith (suffix, p, "-maj") || startsWith (suffix, p, "-Maj")) { minor = true; majFlag = true; p += 4; qualityDone = true; continue; }
                if (startsWith (suffix, p, "mM")) { minor = true; majFlag = true; p += 2; qualityDone = true; continue; }
                if (startsWith (suffix, p, "maj") || startsWith (suffix, p, "Maj") || startsWith (suffix, p, "MAJ")) { majFlag = true; p += 3; qualityDone = true; continue; }
                if (startsWith (suffix, p, "min")) { minor = true; p += 3; qualityDone = true; continue; }
                if (startsWith (suffix, p, "mi") && ! startsWith (suffix, p, "mi(")) { minor = true; p += 2; qualityDone = true; continue; }
                if (startsWith (suffix, p, "dim")) { dim = true; p += 3; qualityDone = true; continue; }
                if (startsWith (suffix, p, "aug")) { aug = true; p += 3; qualityDone = true; continue; }
                if (c == 'M') { majFlag = true; ++p; qualityDone = true; continue; }
                if (c == 'm' || c == '-') { minor = true; ++p; qualityDone = true; continue; }
                if (c == 'o') { dim = true; ++p; qualityDone = true; continue; }
                if (c == '+') { aug = true; ++p; qualityDone = true; continue; }
                qualityDone = true;
            }
            if (startsWith (suffix, p, "maj") || startsWith (suffix, p, "Maj") || (c == 'M' && p + 1 < suffix.size() && std::isdigit ((unsigned char) suffix[p + 1])))
            {
                p += c == 'M' ? 1 : 3;
                if (mainNumber != 0)
                {
                    readNumber();
                    adds.insert (11); // "7(maj7)", "dim7(maj7)"
                }
                else
                    majFlag = true;
                continue;
            }
            if (startsWith (suffix, p, "sus"))
            {
                p += 3;
                sus = 4;
                if (startsWith (suffix, p, "2")) { sus = 2; ++p; }
                else if (startsWith (suffix, p, "4")) { ++p; }
                continue;
            }
            if (startsWith (suffix, p, "add"))
            {
                p += 3;
                const int n = readNumber();
                if (n == 9 || n == 2) adds.insert (14);
                else if (n == 11 || n == 4) adds.insert (17);
                else if (n == 13 || n == 6) adds.insert (21);
                else return false;
                continue;
            }
            if (startsWith (suffix, p, "alt")) { alt = true; p += 3; continue; }
            if (startsWith (suffix, p, "no3")) { noThird = true; p += 3; continue; }
            if (startsWith (suffix, p, "no5")) { noFifth = true; p += 3; continue; }
            if (startsWith (suffix, p, "omit3")) { noThird = true; p += 5; continue; }
            if (startsWith (suffix, p, "omit5")) { noFifth = true; p += 5; continue; }
            if (c == 'b' || c == '#' || c == '+' || (c == '-' && mainNumber != 0))
            {
                const bool flat = c == 'b' || c == '-';
                ++p;
                const int n = readNumber();
                if (n == 5) fifthAlt = flat ? -1 : 1;
                else if (n == 9 || n == 2) alters.insert (flat ? 13 : 15);
                else if (n == 11 || n == 4) { if (flat) return false; alters.insert (18); }
                else if (n == 13 || n == 6) { if (! flat) return false; alters.insert (20); }
                else return false;
                continue;
            }
            if (std::isdigit ((unsigned char) c))
            {
                const int n = readNumber();
                if (n == 0)
                    return false;
                if (mainNumber == 0)
                {
                    if (n == 2 || n == 4 || n == 5) return false;
                    mainNumber = n;
                }
                else if (n == 9) adds.insert (14);
                else if (n == 11) adds.insert (17);
                else if (n == 13) adds.insert (21);
                else return false;
                continue;
            }
            return false; // something we don't know
        }
    }

    std::set<int> iv;
    if (power)
        iv = { 7 };
    else
    {
        int third = (minor || dim) ? 3 : 4;
        if (sus == 2) third = 2;
        if (sus == 4) third = 5;
        if (! noThird)
            iv.insert (third);
        int fifth = dim ? 6 : aug ? 8 : 7;
        if (fifthAlt != 0)
            fifth = fifthAlt < 0 ? 6 : 8;
        const int seventh = majFlag ? 11 : (dim && minor == false && fifthAlt == 0 ? 9 : 10);
        const bool hasSeventh = mainNumber == 7 || mainNumber == 9 || mainNumber == 11 || mainNumber == 13 || alt;
        if (hasSeventh)
            iv.insert (seventh);
        if (mainNumber == 6) iv.insert (9);
        if (mainNumber == 69) { iv.insert (9); iv.insert (14); }
        if (mainNumber == 9) iv.insert (14);
        if (mainNumber == 11) { iv.insert (14); iv.insert (17); }
        if (mainNumber == 13)
        {
            iv.insert (14);
            iv.insert (21);
            if (minor) iv.insert (17);
        }
        if (alt)
        {
            alters.insert (13);
            alters.insert (15);
            alters.insert (20);
            noFifth = true;
        }
        if (! noFifth)
            iv.insert (fifth);
        for (int a : adds)
            iv.insert (a);
        for (int a : alters)
        {
            if (a == 13 || a == 15) iv.erase (14);
            if (a == 18) iv.erase (17);
            if (a == 20) iv.erase (21);
            iv.insert (a);
        }
    }

    out.chord.root = root;
    out.chord.intervals.assign (iv.begin(), iv.end());
    out.bass = bass == root ? -1 : bass;
    out.text = trim (original);
    return true;
}

// ---- Progressions ---------------------------------------------------------------

ParsedProgression parseProgression (const std::string& textIn, double beatsPerBar)
{
    ParsedProgression res;
    std::string text = textIn;
    for (auto& c : text)
        if (c == ',' || c == '\n' || c == '\r' || c == '\t' || c == ';')
            c = ' ';

    auto tokensOf = [] (const std::string& s) {
        std::vector<std::string> t;
        std::string cur;
        for (char c : s)
        {
            if (c == ' ')
            {
                if (! cur.empty()) t.push_back (cur);
                cur.clear();
            }
            else
                cur += c;
        }
        if (! cur.empty()) t.push_back (cur);
        return t;
    };

    // Each bar is a list of slots (a chord symbol, or "-" to hold the previous slot).
    std::vector<std::vector<ChordSymbol>> bars;
    auto isHold = [] (const std::string& t) { return t == "-" || t == "/" || t == "_" || t == "."; };
    auto isRepeat = [] (const std::string& t) { return t == "%"; };
    ChordSymbol last;
    bool haveLast = false;

    auto fail = [&res] (const std::string& tok) {
        res.chords.clear();
        res.error = "Couldn't read \"" + tok + "\" as a chord.";
        return res;
    };

    if (text.find ('|') != std::string::npos)
    {
        std::vector<std::string> segs;
        std::string cur;
        for (char c : text)
        {
            if (c == '|')
            {
                segs.push_back (cur);
                cur.clear();
            }
            else
                cur += c;
        }
        segs.push_back (cur);
        if (! segs.empty() && trim (segs.front()).empty()) segs.erase (segs.begin());
        if (! segs.empty() && trim (segs.back()).empty()) segs.pop_back();
        for (const auto& seg : segs)
        {
            auto toks = tokensOf (seg);
            if (toks.empty() || (toks.size() == 1 && isRepeat (toks[0])))
            {
                if (! bars.empty())
                    bars.push_back (bars.back());
                else if (! toks.empty())
                    return fail (toks[0]);
                continue;
            }
            std::vector<ChordSymbol> slots;
            for (const auto& t : toks)
            {
                if (isHold (t) || isRepeat (t))
                {
                    if (! haveLast) return fail (t);
                    slots.push_back (last);
                    continue;
                }
                ChordSymbol cs;
                if (! parseChordSymbol (t, cs))
                    return fail (t);
                slots.push_back (cs);
                last = cs;
                haveLast = true;
            }
            bars.push_back (slots);
        }
    }
    else
    {
        auto toks = tokensOf (text);
        for (size_t i = 0; i < toks.size(); ++i)
        {
            std::string t = toks[i];
            int count = 1;
            if (auto colon = t.find (':'); colon != std::string::npos)
            {
                count = std::atoi (t.c_str() + colon + 1);
                t = t.substr (0, colon);
                if (count < 1 || count > 64) return fail (toks[i]);
            }
            if ((t.size() >= 2 && (t[0] == 'x' || t[0] == '*') && std::isdigit ((unsigned char) t[1])))
            {
                // "x2" after a chord: hold it for that many bars in total.
                const int n = std::atoi (t.c_str() + 1);
                if (! haveLast || n < 1 || n > 64) return fail (t);
                for (int k = 1; k < n; ++k)
                    bars.push_back ({ last });
                continue;
            }
            if (isHold (t) || isRepeat (t))
            {
                if (! haveLast) return fail (t);
                bars.push_back ({ last });
                continue;
            }
            ChordSymbol cs;
            if (! parseChordSymbol (t, cs))
                return fail (t);
            last = cs;
            haveLast = true;
            for (int k = 0; k < count; ++k)
                bars.push_back ({ cs });
        }
    }

    if (bars.empty())
    {
        res.error = "Type a chord progression, for example: Am7 | D7 | Gmaj7 | Cmaj7";
        return res;
    }
    if (bars.size() > 64)
        bars.resize (64);

    for (size_t b = 0; b < bars.size(); ++b)
    {
        const double slot = beatsPerBar / (double) bars[b].size();
        for (size_t k = 0; k < bars[b].size(); ++k)
        {
            const double start = (double) b * beatsPerBar + (double) k * slot;
            const auto& cs = bars[b][k];
            if (! res.chords.empty() && res.chords.back().symbol.text == cs.text && std::abs (res.chords.back().end() - start) < 1e-9)
                res.chords.back().length += slot; // merge a held chord
            else
                res.chords.push_back ({ start, slot, cs });
        }
    }
    res.bars = (int) bars.size();
    return res;
}

std::vector<ChordSpan> loopToLength (const std::vector<ChordSpan>& chords, double totalBeats)
{
    std::vector<ChordSpan> out;
    if (chords.empty() || totalBeats <= 0.0)
        return out;
    const double len = chords.back().end();
    if (len <= 0.0)
        return out;
    for (double off = 0.0; off < totalBeats - 1e-9; off += len)
        for (const auto& c : chords)
        {
            ChordSpan s = c;
            s.start += off;
            if (s.start >= totalBeats - 1e-9)
                break;
            s.length = std::min (s.length, totalBeats - s.start);
            if (! out.empty() && out.back().symbol.text == s.symbol.text && std::abs (out.back().end() - s.start) < 1e-9)
                out.back().length += s.length;
            else
                out.push_back (s);
        }
    return out;
}

// ---- Key detection --------------------------------------------------------------

Key detectKeyForChords (const std::vector<ChordSpan>& chords)
{
    struct Cand
    {
        const char* scale;
        double prior;
        bool minorThird;
    };
    static const Cand cands[] { { "Major (Ionian)", 2.0, false },
                                { "Natural Minor (Aeolian)", 2.0, true },
                                { "Dorian", 0.7, true },
                                { "Mixolydian", 0.7, false } };
    Key best { 0, findScale ("Major (Ionian)") };
    if (chords.empty())
        return best;
    double total = 0.0;
    for (const auto& c : chords)
        total += c.length;
    double bestScore = -1e9;
    for (const auto& cand : cands)
    {
        const int scaleIdx = findScale (cand.scale);
        if (scaleIdx < 0)
            continue;
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const Key k { tonic, scaleIdx };
            double score = cand.prior, tonicShare = 0.0;
            for (const auto& c : chords)
            {
                const auto pcs = chordPitchClasses (c.symbol.chord);
                double in = 0.0;
                for (int pc : pcs)
                {
                    if (k.contains (pc))
                        in += 1.0;
                    else if (cand.minorThird && pc == pitchClass (tonic + 11))
                        in += 0.8; // the raised leading tone of a minor key (V7 in minor)
                }
                score += 20.0 * c.length / total * in / (double) pcs.size();
                if (! k.contains (c.symbol.chord.root))
                    score -= 1.5 * c.length / total;
                if (c.symbol.chord.root == tonic)
                {
                    const auto& iv = c.symbol.chord.intervals;
                    const bool m3 = std::find (iv.begin(), iv.end(), 3) != iv.end();
                    const bool M3 = std::find (iv.begin(), iv.end(), 4) != iv.end();
                    const bool b7 = std::find (iv.begin(), iv.end(), 10) != iv.end();
                    const bool dominantOnMajor = ! cand.minorThird && M3 && b7 && std::string (cand.scale) != "Mixolydian";
                    if (((cand.minorThird && m3) || (! cand.minorThird && M3) || (! m3 && ! M3)) && ! dominantOnMajor)
                        tonicShare += c.length / total;
                }
            }
            score += 8.0 * tonicShare;
            // Modes need their signature chord: Mixolydian a major bVII, Dorian a major IV.
            const int sig = std::string (cand.scale) == "Mixolydian" ? 10 : std::string (cand.scale) == "Dorian" ? 5 : -1;
            if (sig >= 0)
            {
                bool found = false;
                for (const auto& c : chords)
                {
                    const auto& iv = c.symbol.chord.intervals;
                    found = found || (c.symbol.chord.root == pitchClass (tonic + sig) && std::find (iv.begin(), iv.end(), 4) != iv.end());
                }
                if (! found)
                    score -= 3.0;
            }
            auto isTonicChord = [&] (const ChordSpan& c) {
                if (c.symbol.chord.root != tonic)
                    return false;
                const auto& iv = c.symbol.chord.intervals;
                const bool m3 = std::find (iv.begin(), iv.end(), 3) != iv.end();
                const bool b7 = std::find (iv.begin(), iv.end(), 10) != iv.end();
                if (! cand.minorThird && b7 && std::string (cand.scale) != "Mixolydian")
                    return false; // a dominant 7th is rarely the home chord of a major key
                return cand.minorThird == m3;
            };
            if (isTonicChord (chords.front())) score += 1.5;
            if (isTonicChord (chords.back())) score += 2.0;
            if (score > bestScore + 1e-9)
            {
                bestScore = score;
                best = k;
            }
        }
    }
    return best;
}

// ---- Chord scales ------------------------------------------------------------------

std::vector<int> chordScale (const Chord& chord, const Key& key)
{
    const auto keyPcs = key.pitchClasses();
    const auto ct = chordPitchClasses (chord);
    auto isChordTone = [&ct] (int pc) { return std::find (ct.begin(), ct.end(), pc) != ct.end(); };

    if (keyPcs.size() != 7)
    {
        std::set<int> u (keyPcs.begin(), keyPcs.end());
        u.insert (ct.begin(), ct.end());
        return { u.begin(), u.end() };
    }

    const int root = pitchClass (chord.root);
    std::vector<int> pcs = keyPcs;
    if (std::find (pcs.begin(), pcs.end(), root) == pcs.end())
    {
        // Borrowed root: it replaces the key note a half step away.
        int replace = -1;
        for (int d : { 1, -1 })
        {
            const int n = pitchClass (root + d);
            if (std::find (pcs.begin(), pcs.end(), n) != pcs.end() && ! isChordTone (n))
            {
                replace = n;
                break;
            }
        }
        if (replace < 0)
            for (int d : { 1, -1 })
                if (std::find (pcs.begin(), pcs.end(), pitchClass (root + d)) != pcs.end())
                {
                    replace = pitchClass (root + d);
                    break;
                }
        if (replace >= 0)
            *std::find (pcs.begin(), pcs.end(), replace) = root;
        else
            pcs.push_back (root);
    }

    // The scale as a mode on the chord root: rel[0] = 0, rel[1] = 2nd, ... rel[6] = 7th.
    std::vector<int> rel;
    for (int pc : pcs)
        rel.push_back (pitchClass (pc - root));
    std::sort (rel.begin(), rel.end());
    rel.erase (std::unique (rel.begin(), rel.end()), rel.end());
    if (rel.size() != 7)
    {
        std::set<int> u (pcs.begin(), pcs.end());
        u.insert (ct.begin(), ct.end());
        return { u.begin(), u.end() };
    }

    std::set<int> civ;
    for (int i : chord.intervals)
        civ.insert (pitchClass (i));
    auto has = [&civ] (int x) { return civ.count (x) > 0; };
    const bool isDim7 = has (3) && has (6) && has (9) && ! has (10) && ! has (11);
    for (int r : civ)
    {
        if (r == 0)
            continue;
        int idx = -1;
        switch (r)
        {
            case 1: case 2: idx = 1; break;
            case 3: idx = has (4) ? 1 : 2; break;
            case 4: idx = 2; break;
            case 5: idx = 3; break;
            case 6: idx = has (7) ? 3 : 4; break;
            case 7: idx = 4; break;
            case 8: idx = has (7) ? 5 : 4; break;
            case 9: idx = isDim7 ? 6 : 5; break;
            default: idx = 6; break;
        }
        rel[(size_t) idx] = r;
    }
    std::set<int> out;
    for (int r : rel)
        out.insert (pitchClass (r + root));
    for (int pc : ct)
        out.insert (pc);
    return { out.begin(), out.end() };
}

// ---- Presets --------------------------------------------------------------------------

const std::vector<ProgressionPreset>& progressionPresets()
{
    static const std::vector<ProgressionPreset> p {
        { "ii - V - I (jazz)", false, "2:m7 | 7:7 | 0:maj7 | 0:maj7" },
        { "I - V - vi - IV (pop)", false, "0: | 7: | 9:m | 5:" },
        { "vi - IV - I - V (pop ballad)", false, "9:m | 5: | 0: | 7:" },
        { "I - vi - IV - V (50s / doo-wop)", false, "0: | 9:m | 5: | 7:" },
        { "Canon (I - V - vi - iii - IV - I - IV - V)", false, "0: | 7: | 9:m | 4:m | 5: | 0: | 5: | 7:" },
        { "Jazz cycle (ii - V - I - IV - vii - III - vi)", false, "2:m7 | 7:7 | 0:maj7 | 5:maj7 | 11:m7b5 | 4:7 | 9:m7 | 9:m7" },
        { "Rhythm changes A (I - vi - ii - V)", false, "0:maj7 9:m7 | 2:m7 7:7 | 0:maj7 9:m7 | 2:m7 7:7" },
        { "Neo-soul (IVmaj7 - iii7 - ii7 - Imaj7)", false, "5:maj7 | 4:m7 | 2:m7 | 0:maj7" },
        { "Soul vamp (Imaj7 - IVmaj7)", false, "0:maj7 | 5:maj7" },
        { "12-bar blues", false, "0:7 | 5:7 | 0:7 | 0:7 | 5:7 | 5:7 | 0:7 | 0:7 | 7:7 | 5:7 | 0:7 | 7:7" },
        { "Minor ii - V - i", true, "2:m7b5 | 7:7 | 0:m7 | 0:m7" },
        { "Epic minor (i - VI - III - VII)", true, "0:m | 8: | 3: | 10:" },
        { "Andalusian cadence (flamenco)", true, "0:m | 10: | 8: | 7:" },
        { "Minor blues", true, "0:m7 | 5:m7 | 0:m7 | 0:m7 | 5:m7 | 5:m7 | 0:m7 | 0:m7 | 8:7 | 7:7 | 0:m7 | 7:7" },
        { "Dorian vamp (i - IV)", true, "0:m7 | 5:7" },
        { "Sad cinematic (i - iv - VI - V)", true, "0:m | 5:m | 8:maj7 | 7:" },
    };
    return p;
}

std::string presetText (const ProgressionPreset& p, int tonic)
{
    std::string out;
    std::string pat = p.pattern;
    size_t i = 0;
    while (i < pat.size())
    {
        if (pat[i] == ' ')
        {
            ++i;
            continue;
        }
        if (pat[i] == '|')
        {
            out += " |";
            ++i;
            continue;
        }
        size_t j = pat.find (' ', i);
        if (j == std::string::npos)
            j = pat.size();
        const std::string tok = pat.substr (i, j - i);
        const auto colon = tok.find (':');
        const int semis = std::atoi (tok.substr (0, colon).c_str());
        const std::string suf = colon == std::string::npos ? "" : tok.substr (colon + 1);
        if (! out.empty())
            out += " ";
        out += pitchClassName (tonic + semis) + suf;
        i = j;
    }
    return out;
}

} // namespace imp
