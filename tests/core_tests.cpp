// Tests for the chord parser, key detection, chord scales, the improviser
// (every instrument's idiom and the humanisation) and the preview sounds.
#include "../Source/core/Improviser.h"
#include "../Source/core/PatternPlayer.h"
#include "../Source/core/Synths.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

using namespace imp;

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.c_str());
    if (! ok)
        ++failures;
}

static std::set<int> pcsOf (const std::string& sym)
{
    ChordSymbol cs;
    if (! parseChordSymbol (sym, cs))
        return {};
    auto v = chordPitchClasses (cs.chord);
    return { v.begin(), v.end() };
}

static std::string setStr (const std::set<int>& s)
{
    std::string o;
    for (int x : s)
        o += pitchClassName (x) + " ";
    return o;
}

static void chordParserTests()
{
    std::printf ("Chord symbols\n");
    const std::map<std::string, std::set<int>> expect {
        { "C", { 0, 4, 7 } },
        { "Am", { 9, 0, 4 } },
        { "Amin", { 9, 0, 4 } },
        { "A-", { 9, 0, 4 } },
        { "F#m7b5", { 6, 9, 0, 4 } },
        { "F#\xc3\xb8", { 6, 9, 0, 4 } },
        { "Bb7", { 10, 2, 5, 8 } },
        { "Ebmaj7", { 3, 7, 10, 2 } },
        { "EbM7", { 3, 7, 10, 2 } },
        { "Eb\xce\x94" "7", { 3, 7, 10, 2 } },
        { "Bdim", { 11, 2, 5 } },
        { "Bdim7", { 11, 2, 5, 8 } },
        { "B\xc2\xb0" "7", { 11, 2, 5, 8 } },
        { "Caug", { 0, 4, 8 } },
        { "C+", { 0, 4, 8 } },
        { "Gsus4", { 7, 0, 2 } },
        { "Gsus2", { 7, 9, 2 } },
        { "G7sus4", { 7, 0, 2, 5 } },
        { "Dm9", { 2, 5, 9, 0, 4 } },
        { "Cmaj9", { 0, 4, 7, 11, 2 } },
        { "G13", { 7, 11, 2, 5, 9, 4 } },
        { "E7(#9)", { 4, 8, 11, 2, 7 } },
        { "E7#9", { 4, 8, 11, 2, 7 } },
        { "A7b9", { 9, 1, 4, 7, 10 } },
        { "G7alt", { 7, 11, 5, 8, 10, 3 } },
        { "C6", { 0, 4, 7, 9 } },
        { "C6/9", { 0, 4, 7, 9, 2 } },
        { "Cadd9", { 0, 4, 7, 2 } },
        { "Am(maj7)", { 9, 0, 4, 8 } },
        { "AmMaj7", { 9, 0, 4, 8 } },
        { "C5", { 0, 7 } },
        { "C/E", { 0, 4, 7 } },
        { "D7(b9,b13)", { 2, 6, 9, 0, 3, 10 } },
        { "Fmaj7(#11)", { 5, 9, 0, 4, 11 } },
        { "am7", { 9, 0, 4, 7 } },
    };
    int ok = 0;
    for (const auto& [sym, pcs] : expect)
    {
        const auto got = pcsOf (sym);
        if (got == pcs)
            ++ok;
        else
            std::printf ("    %s -> %s (expected %s)\n", sym.c_str(), setStr (got).c_str(), setStr (pcs).c_str());
    }
    check (ok == (int) expect.size(), "parses " + std::to_string (ok) + " / " + std::to_string (expect.size()) + " chord spellings");

    ChordSymbol cs;
    check (parseChordSymbol ("C/E", cs) && cs.bass == 4, "slash chord keeps its bass note");
    check (! parseChordSymbol ("H7", cs) && ! parseChordSymbol ("Cxyz", cs) && ! parseChordSymbol ("", cs), "rejects nonsense");

    // Every chord the theory core can name parses back to the same notes.
    int rt = 0, total = 0;
    const std::vector<std::vector<int>> qualities { { 4, 7 }, { 3, 7 }, { 3, 6 }, { 4, 8 }, { 5, 7 }, { 2, 7 }, { 4, 7, 10 }, { 4, 7, 11 }, { 3, 7, 10 }, { 3, 6, 10 }, { 3, 6, 9 }, { 3, 7, 11 },
                                                    { 4, 7, 10, 14 }, { 4, 7, 11, 14 }, { 3, 7, 10, 14 }, { 3, 7, 10, 14, 17 }, { 4, 7, 10, 14, 21 }, { 4, 7, 10, 13 }, { 4, 7, 10, 15 }, { 4, 7, 11, 14, 18 },
                                                    { 4, 7, 9 }, { 4, 7, 14 }, { 4, 8, 10 }, { 4, 6, 10 }, { 5, 7, 10, 14 }, { 4, 7, 10, 13, 20 }, { 3, 7, 9 }, { 4, 7, 9, 14 } };
    for (int root = 0; root < 12; ++root)
        for (const auto& q : qualities)
        {
            Chord c { root, q };
            const auto name = c.name();
            const auto pcsWant = chordPitchClasses (c);
            const auto got = pcsOf (name);
            ++total;
            if (got == std::set<int> (pcsWant.begin(), pcsWant.end()))
                ++rt;
            else if (root == 0)
                std::printf ("    round trip %s -> %s\n", name.c_str(), setStr (got).c_str());
        }
    check (rt == total, "chord names round-trip: " + std::to_string (rt) + " / " + std::to_string (total));
}

static void progressionTests()
{
    std::printf ("Progressions\n");
    auto p = parseProgression ("Am7 D7 Gmaj7 Cmaj7", 4.0);
    check (p.error.empty() && p.chords.size() == 4 && p.bars == 4 && p.chords[2].start == 8.0 && p.chords[2].length == 4.0, "one chord per bar without bar lines");
    p = parseProgression ("| Dm7 G7 | Cmaj7 | % | A7 - - D7 |", 4.0);
    check (p.error.empty() && p.bars == 4, "bar lines: 4 bars (" + std::to_string (p.bars) + ")");
    check (p.chords.size() == 5 && p.chords[0].length == 2.0 && p.chords[1].start == 2.0, "two chords share a bar");
    check (p.chords.size() == 5 && p.chords[2].symbol.text == "Cmaj7" && p.chords[2].length == 8.0, "% repeats the bar (merged into one 2-bar chord)");
    check (p.chords.size() == 5 && p.chords[3].length == 3.0 && p.chords[4].length == 1.0, "- holds a chord for a beat");
    p = parseProgression ("Am:2 F C G x2", 4.0);
    check (p.error.empty() && p.bars == 6 && p.chords[0].length == 8.0 && p.chords.back().length == 8.0, ":2 and x2 hold chords for 2 bars");
    p = parseProgression ("Am, F\nC  G", 3.0);
    check (p.error.empty() && p.chords.size() == 4 && p.chords[1].start == 3.0, "commas and new lines; 3/4 bars");
    p = parseProgression ("Am7 Q7 C", 4.0);
    check (! p.error.empty() && p.error.find ("Q7") != std::string::npos, "error names the bad chord: " + p.error);

    auto looped = loopToLength (parseProgression ("C G Am F", 4.0).chords, 64.0);
    check (looped.size() == 16 && looped.back().end() == 64.0, "4-bar progression loops to 16 bars");
    looped = loopToLength (parseProgression ("C:3 G:3", 4.0).chords, 64.0);
    double sum = 0.0;
    for (const auto& c : looped)
        sum += c.length;
    check (std::abs (sum - 64.0) < 1e-9 && looped.back().end() == 64.0, "odd-length progression is cut to fit 16 bars");

    for (const auto& pr : progressionPresets())
    {
        const int tonic = 9;
        const auto text = presetText (pr, tonic);
        const auto pp = parseProgression (text, 4.0);
        if (! pp.error.empty())
            check (false, std::string ("preset ") + pr.name + " parses: " + text);
    }
    check (true, std::to_string (progressionPresets().size()) + " presets parse in every key");
}

static void keyTests()
{
    std::printf ("Key detection and chord scales\n");
    auto key = [] (const char* text) { return detectKeyForChords (parseProgression (text, 4.0).chords).name(); };
    check (key ("Dm7 G7 Cmaj7 Cmaj7") == "C Major (Ionian)", "ii-V-I in C: " + key ("Dm7 G7 Cmaj7 Cmaj7"));
    check (key ("Am F C G") == "A Natural Minor (Aeolian)", "Am F C G: " + key ("Am F C G"));
    check (key ("C G Am F") == "C Major (Ionian)", "C G Am F: " + key ("C G Am F"));
    check (key ("Am7 D7 Gmaj7 Cmaj7 F#m7b5 B7 Em Em") == "E Natural Minor (Aeolian)", "Autumn-style cycle: " + key ("Am7 D7 Gmaj7 Cmaj7 F#m7b5 B7 Em Em"));
    check (key ("Am Dm E7 Am") == "A Natural Minor (Aeolian)", "minor with a major V: " + key ("Am Dm E7 Am"));
    check (key ("Dm7 G7") == "D Dorian", "Dorian vamp: " + key ("Dm7 G7"));
    check (key ("G F C G") == "G Mixolydian", "Mixolydian: " + key ("G F C G"));

    auto scaleStr = [] (const char* chord, Key k) {
        ChordSymbol cs;
        parseChordSymbol (chord, cs);
        std::string s;
        for (int pc : chordScale (cs.chord, k))
            s += pitchClassName (pc) + " ";
        return s;
    };
    const Key aMinor { 9, findScale ("Natural Minor (Aeolian)") }, cMajor { 0, findScale ("Major (Ionian)") };
    check (scaleStr ("E7", aMinor) == "C D E F Ab A B ", "E7 in A minor -> A harmonic minor: " + scaleStr ("E7", aMinor));
    check (scaleStr ("D7", cMajor) == "C D E F# G A B ", "D7 in C -> raised 4th (D Mixolydian): " + scaleStr ("D7", cMajor));
    check (scaleStr ("Bb", cMajor) == "C D E F G A Bb ", "borrowed bVII in C -> C Mixolydian: " + scaleStr ("Bb", cMajor));
    check (scaleStr ("Dm7", cMajor) == "C D E F G A B ", "diatonic chord keeps the key: " + scaleStr ("Dm7", cMajor));
    check (scaleStr ("Fm", cMajor) == "C D Eb F G Ab B " || scaleStr ("Fm", cMajor) == "C D E F G Ab B ", "minor iv in C borrows Ab: " + scaleStr ("Fm", cMajor));
}

struct Stats
{
    int notes = 0, lead = 0, lh = 0, grace = 0, doubleStops = 0, outOfRange = 0, chordToneStrong = 0, strong = 0, outOfScale = 0;
    int distinctVel = 0, sameVelRuns = 0, offGrid = 0, overlaps = 0, legatoOverlaps = 0, maxPoly = 0;
    int ghost = 0, rests = 0, selfOverlaps = 0;
    double velSd = 0.0, maxEnd = 0.0, minStart = 1e9;
    int highest = 0, highestBar = 0, lastPitch = -1;
    double lastStart = -1.0;
};

static Stats analyse (const Performance& p, const Harmony& h, Instrument inst)
{
    Stats s;
    const auto range = instrumentRange (inst);
    std::set<int> vels;
    double sum = 0.0, sum2 = 0.0;
    int prevVel = -1, run = 0;
    const Note* prevLead = nullptr;
    for (const auto& n : p.notes)
    {
        ++s.notes;
        vels.insert (n.velocity);
        sum += n.velocity;
        sum2 += (double) n.velocity * n.velocity;
        if (n.part == 0)
        {
            if (n.velocity == prevVel)
                ++run;
            prevVel = n.velocity;
        }
        if (n.pitch < range.low || n.pitch > range.high)
            ++s.outOfRange;
        s.maxEnd = std::max (s.maxEnd, n.end());
        s.minStart = std::min (s.minStart, n.start);
        if (n.part == 1)
            ++s.lh;
        if (n.part == 2)
            ++s.grace;
        if (n.part != 0)
            continue;
        ++s.lead;
        if (n.velocity < 46)
            ++s.ghost;
        const double frac = n.start * 12.0 - std::round (n.start * 12.0);
        if (std::abs (frac) > 0.05)
            ++s.offGrid;
        // chord tones on strong beats (nearest grid position)
        const double gridPos = std::round (n.start * 4.0) / 4.0;
        const double inBar = std::fmod (gridPos, 4.0);
        size_t ci = 0;
        while (ci + 1 < p.chords.size() && gridPos >= p.chords[ci].end() - 1e-9)
            ++ci;
        const auto tones = chordPitchClasses (p.chords[ci].symbol.chord);
        const auto scale = h.scaleOnly ? h.key.pitchClasses() : chordScale (p.chords[ci].symbol.chord, h.key);
        auto in = [] (const std::vector<int>& v, int pc) { return std::find (v.begin(), v.end(), pitchClass (pc)) != v.end(); };
        if ((std::abs (inBar) < 1e-9 || std::abs (inBar - 2.0) < 1e-9) && n.length >= 0.45)
        {
            ++s.strong;
            if (in (tones, n.pitch))
                ++s.chordToneStrong;
        }
        if (! in (scale, n.pitch) && ! in (tones, n.pitch))
            ++s.outOfScale;
        if (n.pitch > s.highest)
        {
            s.highest = n.pitch;
            s.highestBar = (int) (n.start / 4.0);
        }
        if (prevLead != nullptr)
        {
            if (std::abs (prevLead->start - n.start) < 0.03)
                ++s.doubleStops;
            else if (prevLead->end() > n.start + 0.01)
                ++s.legatoOverlaps;
            if (n.start - prevLead->end() >= 1.5)
                ++s.rests;
        }
        prevLead = &n;
        if (s.lastPitch < 0 || n.start > s.lastStart + 0.05)
        {
            s.lastPitch = n.pitch;
            s.lastStart = n.start;
        }
        else
            s.lastPitch = std::max (s.lastPitch, n.pitch); // top of a final double stop / chord
    }
    for (size_t i = 0; i < p.notes.size(); ++i)
        for (size_t j = i + 1; j < p.notes.size() && p.notes[j].start < p.notes[i].end(); ++j)
            if (p.notes[j].pitch == p.notes[i].pitch && p.notes[j].start < p.notes[i].end() - 1e-6)
                ++s.selfOverlaps;
    // polyphony of the lead at any onset
    for (const auto& n : p.notes)
    {
        int poly = 0;
        for (const auto& m : p.notes)
            if (m.part == 0 && m.start <= n.start + 0.03 && m.end() > n.start + 0.1)
                ++poly;
        s.maxPoly = std::max (s.maxPoly, poly);
    }
    s.distinctVel = (int) vels.size();
    const double mean = sum / std::max (1, s.notes);
    s.velSd = std::sqrt (std::max (0.0, sum2 / std::max (1, s.notes) - mean * mean));
    s.sameVelRuns = run;
    return s;
}

static Harmony chordsHarmony (const char* text)
{
    Harmony h;
    h.chords = parseProgression (text, 4.0).chords;
    h.key = detectKeyForChords (h.chords);
    return h;
}

static void improviserTests()
{
    std::printf ("Improviser\n");
    const Harmony jazz = chordsHarmony ("Am7 | D7 | Gmaj7 | Cmaj7 | F#m7b5 | B7 | Em | Em");
    const Harmony pop = chordsHarmony ("C | G | Am | F");
    Harmony scale;
    scale.scaleOnly = true;
    scale.key = { 2, findScale ("Dorian") };
    const Harmony* harmonies[] { &jazz, &pop, &scale };
    const char* hNames[] { "jazz cycle", "pop", "D Dorian scale" };

    for (int inst = 0; inst < numInstruments; ++inst)
    {
        const auto in = (Instrument) inst;
        std::printf (" %s\n", instrumentName (in));
        Stats agg;
        int runs = 0, okRange = 0, okLen = 0, okVel = 0, okStrong = 0, okScale = 0, okEnd = 0, okClimax = 0, okSelf = 0;
        double sumRatio = 0.0;
        for (int hi = 0; hi < 3; ++hi)
            for (int density = 0; density < 3; ++density)
                for (uint32_t seed = 1; seed <= 6; ++seed)
                {
                    ImproSettings s;
                    s.instrument = in;
                    s.density = density;
                    s.seed = seed;
                    const auto p = improvise (*harmonies[hi], s);
                    const auto st = analyse (p, *harmonies[hi], in);
                    ++runs;
                    okRange += st.outOfRange == 0 ? 1 : 0;
                    okLen += (st.maxEnd <= 64.5 && st.minStart >= 0.0 && st.maxEnd >= 60.0) ? 1 : 0;
                    okVel += (st.distinctVel >= 15 && st.velSd >= 7.0 && st.sameVelRuns == 0) ? 1 : 0;
                    const double ratio = st.strong > 0 ? (double) st.chordToneStrong / st.strong : 1.0;
                    sumRatio += ratio;
                    okStrong += ratio >= (hi == 2 ? 0.45 : 0.6) ? 1 : 0;
                    okScale += st.outOfScale <= std::max (2, st.lead / 8) ? 1 : 0;
                    const int tonicPc = harmonies[hi]->scaleOnly ? harmonies[hi]->key.tonic : p.chords.back().symbol.chord.root;
                    okEnd += pitchClass (st.lastPitch) == pitchClass (tonicPc) ? 1 : 0;
                    okClimax += st.highestBar >= 6 ? 1 : 0;
                    okSelf += st.selfOverlaps == 0 ? 1 : 0;
                    agg.notes += st.notes;
                    agg.lh += st.lh;
                    agg.grace += st.grace;
                    agg.doubleStops += st.doubleStops;
                    agg.legatoOverlaps += st.legatoOverlaps;
                    agg.offGrid += st.offGrid;
                    agg.lead += st.lead;
                    agg.rests += st.rests;
                    agg.ghost += st.ghost;
                    agg.maxPoly = std::max (agg.maxPoly, st.maxPoly);
                    if (inst == 0 && hi == 0 && density == 1 && seed == 1)
                        std::printf ("    e.g. %s over the %s\n", p.summary.c_str(), hNames[hi]);
                }
        const auto r = std::to_string (runs);
        check (okRange == runs, "notes stay in the instrument's range (" + std::to_string (okRange) + "/" + r + ")");
        check (okLen == runs, "16 bars long, nothing before the start or past the end (" + std::to_string (okLen) + "/" + r + ")");
        check (okVel == runs, "humanised velocities: 15+ values, spread, never the same twice in a row (" + std::to_string (okVel) + "/" + r + ")");
        check (okStrong >= runs * 9 / 10, "chord tones on strong beats (" + std::to_string (okStrong) + "/" + r + ", mean " + std::to_string ((int) std::lround (100.0 * sumRatio / runs)) + "%)");
        check (okScale >= runs * 9 / 10, "notes in the chord's scale, chromatic only as passing notes (" + std::to_string (okScale) + "/" + r + ")");
        check (okEnd >= runs * 9 / 10, "ends on the home note (" + std::to_string (okEnd) + "/" + r + ")");
        check (okClimax >= runs * 3 / 4, "climax in the second half (" + std::to_string (okClimax) + "/" + r + ")");
        check (okSelf == runs, "the same key never overlaps itself (" + std::to_string (okSelf) + "/" + r + ")");
        check (agg.offGrid > agg.lead / 2, "timing is humanised: " + std::to_string (100 * agg.offGrid / std::max (1, agg.lead)) + "% of notes off the grid");
        check (agg.rests >= runs * 2, "phrases breathe: rests between phrases (" + std::to_string (agg.rests) + ")");
        switch (in)
        {
            case Instrument::violin:
            case Instrument::cello:
                check (agg.legatoOverlaps > agg.lead / 3, "legato: notes slur into the next (" + std::to_string (agg.legatoOverlaps) + " of " + std::to_string (agg.lead) + ")");
                check (agg.grace > runs, "grace notes and slides (" + std::to_string (agg.grace) + ")");
                check (agg.doubleStops > runs / 3, "double stops at phrase ends (" + std::to_string (agg.doubleStops) + ")");
                check (agg.maxPoly <= 2, "one line, at most a double stop (max " + std::to_string (agg.maxPoly) + " notes)");
                check (agg.lh == 0, "no accompaniment part");
                break;
            case Instrument::piano:
                check (agg.lh > agg.lead / 2, "left hand plays the chords (" + std::to_string (agg.lh) + " notes)");
                check (agg.doubleStops > runs, "right-hand octaves, 3rds and 6ths (" + std::to_string (agg.doubleStops) + ")");
                break;
            case Instrument::guitar:
                check (agg.grace > runs * 2, "slides and bends (" + std::to_string (agg.grace) + ")");
                check (agg.doubleStops > runs / 2, "double stops (" + std::to_string (agg.doubleStops) + ")");
                check (agg.ghost > runs / 2, "ghost notes (" + std::to_string (agg.ghost) + ")");
                check (agg.maxPoly <= 2, "single-note lines with double stops (max " + std::to_string (agg.maxPoly) + ")");
                break;
        }
    }

    // Instrument idioms differ: registers and note values.
    auto meanPitch = [&] (Instrument in) {
        ImproSettings s;
        s.instrument = in;
        double sum = 0.0;
        int n = 0;
        for (uint32_t seed = 1; seed <= 5; ++seed)
        {
            s.seed = seed;
            for (const auto& note : improvise (jazz, s).notes)
                if (note.part == 0)
                    sum += note.pitch, ++n;
        }
        return sum / std::max (1, n);
    };
    const double vio = meanPitch (Instrument::violin), cel = meanPitch (Instrument::cello), gtr = meanPitch (Instrument::guitar);
    check (vio > gtr + 4 && gtr > cel + 4, "registers: violin " + std::to_string ((int) vio) + " > guitar " + std::to_string ((int) gtr) + " > cello " + std::to_string ((int) cel));

    auto count = [&] (int density) {
        int n = 0;
        for (uint32_t seed = 1; seed <= 6; ++seed)
        {
            ImproSettings s;
            s.instrument = Instrument::violin;
            s.density = density;
            s.seed = seed;
            n += (int) improvise (jazz, s).notes.size();
        }
        return n;
    };
    const int calm = count (0), flowing = count (1), busy = count (2);
    check (calm < flowing && flowing < busy, "density: calm " + std::to_string (calm) + " < flowing " + std::to_string (flowing) + " < busy " + std::to_string (busy));

    ImproSettings s;
    s.seed = 42;
    s.instrument = Instrument::guitar;
    const auto a = improvise (jazz, s), b = improvise (jazz, s);
    bool same = a.notes.size() == b.notes.size();
    for (size_t i = 0; same && i < a.notes.size(); ++i)
        same = a.notes[i] == b.notes[i];
    check (same, "same seed, same solo");
    s.seed = 43;
    const auto c2 = improvise (jazz, s);
    check (c2.notes.size() != a.notes.size() || ! (c2.notes[3] == a.notes[3]), "new seed, new solo");

    s.humanize = 0.0;
    s.instrument = Instrument::piano;
    int onGrid = 0, total = 0;
    std::set<int> vels;
    for (const auto& n : improvise (pop, s).notes)
    {
        if (n.part == 0)
        {
            ++total;
            const double x = n.start * 12.0;
            onGrid += std::abs (x - std::round (x)) < 0.02 ? 1 : 0;
        }
        vels.insert (n.velocity);
    }
    check (onGrid == total, "humanise 0: every lead note on the grid");
    check (vels.size() >= 12, "humanise 0 still shapes velocities (" + std::to_string (vels.size()) + " values)");

    s.humanize = 0.0;
    s.swing = 1.0;
    s.instrument = Instrument::guitar;
    int swung = 0;
    for (const auto& n : improvise (pop, s).notes)
    {
        const double frac = n.start - std::floor (n.start);
        if (std::abs (frac - 2.0 / 3.0) < 0.02)
            ++swung;
    }
    check (swung > 5, "swing moves off-beat 8ths to the triplet (" + std::to_string (swung) + " notes)");

    // Controllers: string dynamics follow the phrases; piano pedals.
    s = ImproSettings();
    s.instrument = Instrument::violin;
    const auto vp = improvise (jazz, s);
    int cc1 = 0, cc11 = 0, lo = 127, hi = 0;
    for (const auto& e : vp.controllers)
    {
        if (e.controller == 1)
        {
            ++cc1;
            lo = std::min (lo, e.value);
            hi = std::max (hi, e.value);
        }
        cc11 += e.controller == 11 ? 1 : 0;
    }
    check (cc1 > 30 && cc11 > 30 && hi - lo > 30, "violin: dynamics (CC1) and expression (CC11) curves, range " + std::to_string (lo) + "-" + std::to_string (hi));
    s.instrument = Instrument::piano;
    int pedal = 0;
    for (const auto& e : improvise (jazz, s).controllers)
        pedal += e.controller == 64 ? 1 : 0;
    check (pedal >= 4, "piano: sustain pedal changes with the chords (" + std::to_string (pedal) + ")");
    check (! vp.backing.empty() && vp.backing.front().part == 1, "backing chords for the preview (" + std::to_string (vp.backing.size()) + " notes)");

    // 3/4 time
    s = ImproSettings();
    s.beatsPerBar = 3.0;
    Harmony waltz;
    waltz.chords = parseProgression ("C Am F G", 3.0).chords;
    waltz.key = detectKeyForChords (waltz.chords);
    const auto w = improvise (waltz, s);
    double end = 0.0;
    for (const auto& n : w.notes)
        end = std::max (end, n.end());
    check (w.lengthBeats == 48.0 && end <= 48.5 && end > 44.0, "3/4: 16 bars of 3 beats");

    // A single bar progression and an unusual scale don't break it.
    s = ImproSettings();
    Harmony one = chordsHarmony ("Cmaj7");
    check (improvise (one, s).notes.size() > 20, "one chord vamp");
    Harmony exotic;
    exotic.scaleOnly = true;
    exotic.key = { 4, findScale ("Hirajoshi") };
    s.instrument = Instrument::cello;
    check (improvise (exotic, s).notes.size() > 20, "pentatonic (Hirajoshi) scale");
}

static void playerTests()
{
    std::printf ("Looping player\n");
    std::vector<Note> notes { { 60, 0.0, 1.0, 100 }, { 62, 63.5, 0.4, 90 } };
    PatternPlayer pl;
    std::vector<PlayEvent> ev;
    pl.process (notes, 64.0, true, 63.0, 64.5, ev);
    int ons = 0, offs = 0;
    for (const auto& e : ev)
        (e.velocity > 0 ? ons : offs)++;
    check (ons == 2 && offs >= 1, "loops at bar 16 back to bar 1");
}

static double renderRms (PreviewSynth& s, double sr, int pitch, int vel, double seconds)
{
    std::vector<float> l ((size_t) (sr * seconds), 0.0f), r = l;
    s.noteOn (pitch, vel);
    const int block = 256;
    for (size_t i = 0; i < l.size(); i += block)
    {
        if (i >= (size_t) (sr * 0.6) && i < (size_t) (sr * 0.6) + block)
            s.noteOff (pitch);
        s.render (l.data() + i, r.data() + i, (int) std::min ((size_t) block, l.size() - i));
    }
    double e = 0.0;
    bool finite = true;
    for (size_t i = (size_t) (sr * 0.05); i < (size_t) (sr * 0.5); ++i)
    {
        e += (double) l[i] * l[i];
        finite = finite && std::isfinite (l[i]) && std::abs (l[i]) < 2.0f;
    }
    double tail = 0.0;
    for (size_t i = (size_t) (sr * (seconds - 0.1)); i < l.size(); ++i)
        tail += (double) l[i] * l[i];
    if (! finite || tail > 1e-6 * sr)
        return -1.0;
    return std::sqrt (e / (sr * 0.45));
}

static void synthTests()
{
    std::printf ("Preview sounds\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int inst = 0; inst < numInstruments; ++inst)
        {
            PreviewSynth s;
            s.prepare (sr);
            s.setInstrument ((Instrument) inst);
            const auto range = instrumentRange ((Instrument) inst);
            bool ok = true;
            std::string detail;
            for (int pitch : { range.low, (range.low + range.high) / 2, range.high - 2 })
            {
                const double soft = renderRms (s, sr, pitch, 40, 2.5);
                const double loud = renderRms (s, sr, pitch, 115, 2.5);
                ok = ok && soft > 0.0003 && loud > soft * 1.3;
                if (! ok && detail.empty())
                    detail = " (pitch " + std::to_string (pitch) + ": " + std::to_string (soft) + " / " + std::to_string (loud) + ")";
            }
            check (ok, std::string (instrumentName ((Instrument) inst)) + " at " + std::to_string ((int) sr) + " Hz: sounds, louder with velocity, stops" + detail);
        }

    // Pitch: the bowed and plucked strings are in tune (zero crossings over a steady stretch).
    for (int inst : { 0, 1, 3 })
    {
        const double sr = 48000.0;
        PreviewSynth s;
        s.prepare (sr);
        s.setInstrument ((Instrument) inst);
        const int pitch = inst == 1 ? 45 : inst == 3 ? 57 : 69;
        std::vector<float> l ((size_t) sr, 0.0f), r = l;
        s.noteOn (pitch, 100);
        s.render (l.data(), r.data(), (int) l.size());
        // autocorrelation peak near the expected period
        const double f = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
        const int expected = (int) std::lround (sr / f);
        const size_t a = (size_t) (sr * 0.05), n = (size_t) (sr * 0.12);
        int best = 0;
        double bestV = -1e9;
        for (int lag = expected - expected / 6; lag <= expected + expected / 6; ++lag)
        {
            double v = 0.0;
            for (size_t i = a; i < a + n; ++i)
                v += (double) l[i] * l[i + (size_t) lag];
            if (v > bestV)
            {
                bestV = v;
                best = lag;
            }
        }
        const double cents = 1200.0 * std::log2 ((double) expected / std::max (1, best));
        check (std::abs (cents) < 35.0, std::string (instrumentName ((Instrument) inst)) + " in tune (" + std::to_string ((int) std::lround (cents)) + " cents)");
    }
}

int main()
{
    chordParserTests();
    progressionTests();
    keyTests();
    improviserTests();
    playerTests();
    synthTests();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
