#include "Improviser.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace imp
{
// ---- Names -----------------------------------------------------------------------

const char* instrumentName (Instrument i)
{
    switch (i)
    {
        case Instrument::violin: return "Violin";
        case Instrument::cello: return "Cello";
        case Instrument::piano: return "Piano";
        case Instrument::guitar: return "Guitar";
    }
    return "Violin";
}

const char* instrumentStyleBlurb (Instrument i)
{
    switch (i)
    {
        case Instrument::violin:
            return "Singing legato lines up high: slurred steps, slides into leaps, grace notes, the odd trill, double stops at phrase ends.";
        case Instrument::cello:
            return "Broad, lyrical lines low down: wide leaps and arpeggios, long bowed notes, portamento slides, fifths and sixths double stops.";
        case Instrument::piano:
            return "Right-hand runs, triplets and octaves over a left hand that changes through the solo (held, comping, broken chords, block chords), with pedal.";
        case Instrument::guitar:
            return "Lead-guitar licks: pentatonic phrasing, syncopation, repeated-note runs, slides and bends as grace notes, double stops, ghost notes.";
    }
    return "";
}

Range instrumentRange (Instrument i)
{
    switch (i)
    {
        case Instrument::violin: return { 55, 100 }; // G3 (open G) up
        case Instrument::cello: return { 36, 76 };   // C2 (open C) up
        case Instrument::piano: return { 33, 96 };   // both hands
        case Instrument::guitar: return { 40, 88 };  // E2 (open E) up
    }
    return { 36, 96 };
}

// ---- Random ------------------------------------------------------------------------

double Rng::gauss()
{
    if (haveSpare)
    {
        haveSpare = false;
        return spare;
    }
    double u = 0.0, v = 0.0, s = 0.0;
    do
    {
        u = uniform() * 2.0 - 1.0;
        v = uniform() * 2.0 - 1.0;
        s = u * u + v * v;
    } while (s >= 1.0 || s == 0.0);
    const double m = std::sqrt (-2.0 * std::log (s) / s);
    spare = v * m;
    haveSpare = true;
    return u * m;
}

size_t Rng::pick (const std::vector<double>& w)
{
    double total = 0.0;
    for (double x : w)
        total += std::max (0.0, x);
    if (total <= 0.0)
        return 0;
    double r = uniform() * total;
    for (size_t i = 0; i < w.size(); ++i)
    {
        r -= std::max (0.0, w[i]);
        if (r < 0.0)
            return i;
    }
    return w.size() - 1;
}

namespace
{
// ---- Rhythm cells ----------------------------------------------------------------------

enum CellId
{
    cQ,    // quarter
    cH,    // half
    cDH,   // dotted half
    cW,    // whole
    cE2,   // two 8ths
    cDE,   // dotted 8th + 16th
    cSD,   // 16th + dotted 8th (snap)
    cS4,   // four 16ths
    cT3,   // 8th-note triplet
    cES2,  // 8th + two 16ths
    cS2E,  // two 16ths + 8th
    cRE,   // 8th rest + 8th (offbeat entry)
    cSYNC, // 8th, quarter, 8th (syncopation, 2 beats)
    cDQE,  // dotted quarter + 8th (2 beats)
    cQT,   // quarter-note triplet (2 beats)
    cS6,   // 16th-note sextuplet
    cRQ,   // quarter rest
    numCells
};

const std::vector<double>& cellDurations (int id)
{
    static const std::vector<std::vector<double>> c {
        { 1.0 },
        { 2.0 },
        { 3.0 },
        { 4.0 },
        { 0.5, 0.5 },
        { 0.75, 0.25 },
        { 0.25, 0.75 },
        { 0.25, 0.25, 0.25, 0.25 },
        { 1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0 },
        { 0.5, 0.25, 0.25 },
        { 0.25, 0.25, 0.5 },
        { -0.5, 0.5 },
        { 0.5, 1.0, 0.5 },
        { 1.5, 0.5 },
        { 2.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0 },
        { 1.0 / 6.0, 1.0 / 6.0, 1.0 / 6.0, 1.0 / 6.0, 1.0 / 6.0, 1.0 / 6.0 },
        { -1.0 },
    };
    return c[(size_t) id];
}

double cellLength (int id)
{
    double s = 0.0;
    for (double d : cellDurations (id))
        s += std::abs (d);
    return s;
}

double cellShortest (int id)
{
    double m = 99.0;
    for (double d : cellDurations (id))
        if (d > 0.0)
            m = std::min (m, d);
    return m;
}

using Weights = std::vector<std::pair<int, double>>;

// ---- Instrument profiles ---------------------------------------------------------------

struct Profile
{
    Range range, comfort;
    Weights cells[3]; // calm, flowing, busy
    double stepBias = 1.0, leapTolerance = 1.0, arpeggio = 0.4, repeatPenalty = 1.5;
    int maxLeap = 12;
    double chromatic = 0.1, grace = 0.1, slide = 0.0, trill = 0.0, doubleStop = 0.0, ghost = 0.0;
    double repeatLick = 0.0, octaves = 0.0, harmonise = 0.0;
    bool legato = false, penta = false;
    double overlap = 0.04;
    double timingSd = 0.015, lateBias = 0.0;
    double velBase = 72.0;
    double restMin = 0.5, restMax = 1.0; // bars of rest after a phrase
    double tailMin = 1.0, tailMax = 2.0; // beats of the phrase's last note
    std::vector<std::pair<double, double>> entries; // (beats after the phrase start, weight)
    double pickup = 0.2;
};

Profile profileFor (Instrument inst)
{
    Profile p;
    switch (inst)
    {
        case Instrument::violin:
            p.range = { 55, 100 };
            p.comfort = { 64, 91 };
            p.cells[0] = { { cH, 3 }, { cDH, 1.5 }, { cW, 0.8 }, { cQ, 3 }, { cDQE, 2.5 }, { cE2, 1.2 }, { cQT, 0.8 } };
            p.cells[1] = { { cQ, 3 }, { cE2, 4 }, { cDQE, 2.5 }, { cH, 2 }, { cT3, 1.2 }, { cDE, 1 }, { cS4, 0.6 }, { cQT, 0.8 } };
            p.cells[2] = { { cE2, 4 }, { cS4, 3 }, { cT3, 2 }, { cES2, 2 }, { cS2E, 2 }, { cQ, 1.5 }, { cH, 0.6 }, { cDQE, 1 }, { cS6, 0.5 } };
            p.stepBias = 1.35;
            p.leapTolerance = 1.0;
            p.arpeggio = 0.35;
            p.repeatPenalty = 2.2;
            p.maxLeap = 12;
            p.chromatic = 0.12;
            p.grace = 0.2;
            p.slide = 0.35;
            p.trill = 0.18;
            p.doubleStop = 0.35;
            p.legato = true;
            p.overlap = 0.05;
            p.timingSd = 0.02;
            p.lateBias = 0.008;
            p.velBase = 70.0;
            p.restMin = 0.35;
            p.restMax = 0.8;
            p.tailMin = 1.5;
            p.tailMax = 3.0;
            p.entries = { { 0.0, 3 }, { 1.0, 2 }, { 0.5, 1 }, { 2.0, 0.6 } };
            p.pickup = 0.3;
            break;
        case Instrument::cello:
            p.range = { 36, 76 };
            p.comfort = { 41, 67 };
            p.cells[0] = { { cH, 4 }, { cW, 2 }, { cDH, 2 }, { cQ, 2 }, { cDQE, 2.5 }, { cQT, 0.6 } };
            p.cells[1] = { { cQ, 4 }, { cH, 3 }, { cE2, 3 }, { cDQE, 2.5 }, { cT3, 0.8 }, { cDH, 1 }, { cQT, 0.7 } };
            p.cells[2] = { { cE2, 4 }, { cQ, 3 }, { cS4, 1.5 }, { cT3, 1.5 }, { cES2, 1.2 }, { cH, 1 }, { cDQE, 1.5 } };
            p.stepBias = 0.95;
            p.leapTolerance = 1.5;
            p.arpeggio = 0.8;
            p.repeatPenalty = 1.8;
            p.maxLeap = 12;
            p.chromatic = 0.08;
            p.grace = 0.1;
            p.slide = 0.3;
            p.doubleStop = 0.3;
            p.legato = true;
            p.overlap = 0.06;
            p.timingSd = 0.024;
            p.lateBias = 0.012;
            p.velBase = 68.0;
            p.restMin = 0.4;
            p.restMax = 0.9;
            p.tailMin = 2.0;
            p.tailMax = 3.0;
            p.entries = { { 0.0, 4 }, { 1.0, 1.5 }, { 2.0, 0.8 } };
            p.pickup = 0.25;
            break;
        case Instrument::piano:
            p.range = { 60, 96 };
            p.comfort = { 64, 88 };
            p.cells[0] = { { cQ, 3 }, { cE2, 3 }, { cH, 2 }, { cDQE, 2 }, { cT3, 1 }, { cDE, 0.8 } };
            p.cells[1] = { { cE2, 5 }, { cT3, 2 }, { cS4, 1.5 }, { cQ, 2 }, { cES2, 1.5 }, { cS2E, 1 }, { cDE, 1 }, { cDQE, 1 } };
            p.cells[2] = { { cS4, 4 }, { cE2, 3 }, { cT3, 2 }, { cS6, 1 }, { cES2, 2 }, { cS2E, 2 }, { cQ, 0.8 } };
            p.stepBias = 1.05;
            p.leapTolerance = 1.1;
            p.arpeggio = 0.6;
            p.repeatPenalty = 2.0;
            p.maxLeap = 9;
            p.chromatic = 0.2;
            p.grace = 0.08;
            p.octaves = 0.7;
            p.harmonise = 0.35;
            p.timingSd = 0.012;
            p.lateBias = 0.0;
            p.velBase = 72.0;
            p.restMin = 0.4;
            p.restMax = 0.8;
            p.tailMin = 1.0;
            p.tailMax = 2.0;
            p.entries = { { 0.0, 3 }, { 0.5, 1 }, { 1.0, 1.5 } };
            p.pickup = 0.35;
            break;
        case Instrument::guitar:
            p.range = { 52, 88 };
            p.comfort = { 55, 81 };
            p.cells[0] = { { cQ, 3 }, { cE2, 3 }, { cH, 1.5 }, { cRE, 2 }, { cSYNC, 2 }, { cDQE, 1.2 }, { cRQ, 0.8 } };
            p.cells[1] = { { cE2, 4 }, { cSYNC, 2.5 }, { cRE, 2 }, { cS4, 1.5 }, { cT3, 1.5 }, { cSD, 1 }, { cQ, 2 }, { cES2, 1.5 }, { cRQ, 0.6 } };
            p.cells[2] = { { cS4, 3.5 }, { cS6, 1.5 }, { cT3, 2 }, { cE2, 3 }, { cSYNC, 2 }, { cES2, 2 }, { cS2E, 2 }, { cRE, 1 } };
            p.stepBias = 1.0;
            p.leapTolerance = 0.9;
            p.arpeggio = 0.3;
            p.repeatPenalty = 0.7;
            p.maxLeap = 7;
            p.chromatic = 0.15;
            p.grace = 0.3;
            p.doubleStop = 0.18;
            p.ghost = 0.15;
            p.repeatLick = 0.3;
            p.penta = true;
            p.timingSd = 0.016;
            p.lateBias = -0.002;
            p.velBase = 76.0;
            p.restMin = 0.4;
            p.restMax = 0.9;
            p.tailMin = 1.0;
            p.tailMax = 2.0;
            p.entries = { { 0.5, 2.5 }, { 0.0, 2 }, { 1.0, 1.5 }, { 1.5, 1 } };
            p.pickup = 0.35;
            break;
    }
    return p;
}

// ---- Pitch helpers -------------------------------------------------------------------------

bool hasPc (const std::vector<int>& pcs, int pc)
{
    return std::find (pcs.begin(), pcs.end(), pitchClass (pc)) != pcs.end();
}

int nearestInSet (int target, const std::vector<int>& pcs, int lo, int hi)
{
    int best = -1, bestD = 999;
    for (int p = lo; p <= hi; ++p)
        if (hasPc (pcs, p) && std::abs (p - target) < bestD)
        {
            bestD = std::abs (p - target);
            best = p;
        }
    return best < 0 ? std::clamp (target, lo, hi) : best;
}

// Index of a pitch in an (ascending, from C) pitch-class set, counting across octaves.
int degreeOf (int pitch, const std::vector<int>& sortedPcs)
{
    const int n = (int) sortedPcs.size();
    const int oct = (int) std::floor (pitch / 12.0);
    const int pc = pitchClass (pitch);
    int idx = 0;
    for (int i = 0; i < n; ++i)
        if (sortedPcs[(size_t) i] <= pc)
            idx = i;
    return oct * n + idx;
}

int pitchOfDegree (int degree, const std::vector<int>& sortedPcs)
{
    const int n = (int) sortedPcs.size();
    const int oct = (int) std::floor ((double) degree / n);
    const int idx = degree - oct * n;
    return oct * 12 + sortedPcs[(size_t) idx];
}

// ---- Working events ----------------------------------------------------------------------------

struct Ev
{
    double start = 0.0, dur = 1.0; // on the grid, in beats
    int pitch = -1;
    int strength = 0;   // 2 downbeat / half bar, 1 on a beat, 0 off the beat
    int phrase = 0, role = 0;
    double phraseU = 0.0; // 0..1 through the phrase
    bool phraseStart = false, phraseEnd = false, finalNote = false;
    int part = 0;       // 0 lead, 1 left hand, 2 ornament
    bool ghost = false, doubleStop = false, trill = false, accent = false;
    int cell = -1, cellPos = 0, cellSize = 1;
    int lhVoice = 0, lhVoices = 1; // left-hand chord: index from the bottom
    double length = -1.0; // sounding length (set by articulation)
};

struct Ctx
{
    const Harmony& h;
    const ImproSettings& s;
    Profile prof;
    Rng rng;
    double bpb, total;
    std::vector<ChordSpan> chords;
    std::vector<std::vector<int>> chordTones, scales;
    std::vector<int> keySorted;   // the key's pitch classes, ascending from C
    std::vector<int> penta;       // pentatonic subset of the key (guitar)
    int tonic;

    Ctx (const Harmony& hh, const ImproSettings& ss) : h (hh), s (ss), prof (profileFor (ss.instrument)), rng (ss.seed * 7919ull + (uint64_t) ss.instrument * 104729ull + 17ull)
    {
        bpb = std::max (1.0, s.beatsPerBar);
        total = std::max (1, s.bars) * bpb;
        tonic = h.key.tonic;
        auto kp = h.key.pitchClasses();
        keySorted = kp;
        std::sort (keySorted.begin(), keySorted.end());
        keySorted.erase (std::unique (keySorted.begin(), keySorted.end()), keySorted.end());

        if (h.scaleOnly || h.chords.empty())
        {
            const Chord tonicChord = diatonicChord (h.key, h.key.tonic, Extension::triad);
            ChordSpan span;
            span.start = 0.0;
            span.length = total;
            span.symbol.chord = tonicChord;
            span.symbol.text = tonicChord.name();
            chords = { span };
            chordTones = { chordPitchClasses (tonicChord) };
            scales = { keySorted };
        }
        else
        {
            chords = loopToLength (h.chords, total);
            for (const auto& c : chords)
            {
                chordTones.push_back (chordPitchClasses (c.symbol.chord));
                scales.push_back (chordScale (c.symbol.chord, h.key));
            }
        }

        // Pentatonic: drop the two notes a half step above another scale note.
        const bool minorish = h.key.contains (tonic + 3) && ! h.key.contains (tonic + 4);
        for (int iv : minorish ? std::vector<int> { 0, 3, 5, 7, 10 } : std::vector<int> { 0, 2, 4, 7, 9 })
            penta.push_back (pitchClass (tonic + iv));
        if (minorish)
            penta.push_back (pitchClass (tonic + 6)); // the blue note
    }

    size_t chordIndexAt (double beat) const
    {
        for (size_t i = 0; i < chords.size(); ++i)
            if (beat < chords[i].end() - 1e-9)
                return i;
        return chords.size() - 1;
    }
    const std::vector<int>& tonesAt (double beat) const { return chordTones[chordIndexAt (beat)]; }
    const std::vector<int>& scaleAt (double beat) const { return scales[chordIndexAt (beat)]; }

    int strengthAt (double beat) const
    {
        const double pos = beat - std::floor (beat / bpb + 1e-9) * bpb;
        const double frac = pos - std::floor (pos + 1e-9);
        if (frac > 1e-6 && frac < 1.0 - 1e-6)
            return 0;
        const double r = std::round (pos);
        if (r < 1e-6 || (std::fmod (bpb, 2.0) < 1e-9 && std::abs (r - bpb / 2.0) < 1e-6))
            return 2;
        return 1;
    }

    // Overall shape of the solo: builds to a climax around bar 13, then settles.
    double intensity (double beat) const
    {
        const double u = std::clamp (beat / total, 0.0, 1.0);
        double base;
        if (u < 0.82)
        {
            const double x = std::sin (0.5 * 3.14159265358979 * u / 0.82);
            base = 0.32 + 0.6 * x * x;
        }
        else
            base = 0.92 - (u - 0.82) / 0.18 * 0.3;
        return std::clamp (base + 0.15 * (s.density - 1), 0.1, 1.0);
    }
};

// ---- Rhythm ------------------------------------------------------------------------------------------

struct Slot
{
    double start, dur;
    bool rest;
    int cell, cellPos, cellSize;
    int motifNote = -1, motifRep = 0; // a note of the motif: its index in the motif, and which repeat
};

void fillRhythm (Ctx& c, double from, double to, std::vector<Slot>& out)
{
    double t = from;
    const auto& weights = c.prof.cells[std::clamp (c.s.density, 0, 2)];
    int guard = 0;
    while (t < to - 1e-6 && ++guard < 400)
    {
        const double remaining = to - t;
        const double frac = t - std::floor (t + 1e-9);
        if (frac > 1e-6)
        {
            // Off the beat: one note that reaches the next beat (sometimes tied over it).
            double d = std::ceil (t - 1e-9) - t;
            if (d < 0.2 && remaining > d + 0.5)
                d += 0.5;
            d = std::min (d, remaining);
            out.push_back ({ t, d, false, -1, 0, 1 });
            t += d;
            continue;
        }
        const double posInBar = t - std::floor (t / c.bpb + 1e-9) * c.bpb;
        const double inten = c.intensity (t);
        std::vector<double> w;
        std::vector<int> ids;
        for (const auto& [id, wt] : weights)
        {
            const double len = cellLength (id);
            if (len > remaining + 1e-9)
                continue;
            if (len >= 2.0 - 1e-9 && posInBar + len > c.bpb + 1e-9)
                continue; // long cells stay inside the bar
            if (len >= 2.0 - 1e-9 && std::fmod (posInBar, 2.0) > 1e-6 && c.bpb >= 4.0 && len < 3.0)
                continue; // 2-beat cells start on beat 1 or 3
            double x = wt;
            const double shortest = cellShortest (id);
            if (shortest < 0.5 - 1e-9)
                x *= 0.35 + 1.3 * inten;
            if (len >= 2.0 - 1e-9)
                x *= 1.7 - 1.1 * inten;
            ids.push_back (id);
            w.push_back (x);
        }
        if (ids.empty())
        {
            const double d = std::min (remaining, 1.0);
            out.push_back ({ t, d, false, -1, 0, 1 });
            t += d;
            continue;
        }
        const int id = ids[c.rng.pick (w)];
        const auto& durs = cellDurations (id);
        int k = 0;
        for (double d : durs)
        {
            out.push_back ({ t, std::abs (d), d < 0.0, id, k++, (int) durs.size() });
            t += std::abs (d);
        }
    }
}

// ---- Melody -----------------------------------------------------------------------------------------

struct LineState
{
    int cur = -1;
    int lastInterval = 0;
    int forceNext = -1;
};

int choosePitch (Ctx& c, const Ev& e, int target, LineState& st, int momentum, bool isLast, int endWish)
{
    const auto& prof = c.prof;
    const auto& tones = c.tonesAt (e.start);
    const auto& scale = c.scaleAt (e.start);
    const bool scaleOnly = c.h.scaleOnly || c.h.chords.empty();
    const bool fast = e.dur < 0.4;
    const int cur = st.cur;
    const int lo = std::max (prof.range.low, cur - prof.maxLeap), hi = std::min (prof.range.high, cur + prof.maxLeap);
    std::vector<int> cands;
    std::vector<double> w;
    for (int p = lo; p <= hi; ++p)
    {
        const bool inScale = hasPc (scale, p);
        const bool ct = hasPc (tones, p);
        if (! inScale && ! ct)
            continue;
        double sc = 0.0;
        const int d = p - cur, ad = std::abs (d);
        if (e.strength == 2 || e.dur >= 1.0 - 1e-9 || isLast)
            sc += ct ? (scaleOnly ? 1.6 : 3.0) : (scaleOnly ? -0.4 : -2.5);
        else if (e.strength == 1)
            sc += ct ? 1.2 : -0.3;
        else
            sc += ct ? prof.arpeggio * 1.5 : 0.4;

        if (ad == 0)
            sc -= prof.repeatPenalty;
        else if (ad <= 2)
            sc += 2.0 * prof.stepBias;
        else if (ad <= 4)
            sc += 0.8;
        else
            sc -= (ad - 4) * 0.35 / prof.leapTolerance;
        if (ad == 6 || ad == 11)
            sc -= 1.5;
        if (ad >= 5 && fast)
            sc -= 1.5; // no big leaps in fast notes

        // After a leap, step back the other way.
        if (std::abs (st.lastInterval) >= 5 && ad > 0)
        {
            if ((d > 0) != (st.lastInterval > 0) && ad <= 2)
                sc += 2.5;
            else if ((d > 0) == (st.lastInterval > 0) && ad >= 3)
                sc -= 2.0;
        }
        sc -= std::abs (p - target) * 0.22;
        if (fast && momentum != 0 && ad > 0 && ad <= 2 && (d > 0) == (momentum > 0))
            sc += 1.5; // runs keep going
        if (prof.penta)
        {
            if (hasPc (c.penta, p))
                sc += 0.8;
            else if (! ct)
                sc -= 0.6;
        }
        if (p < prof.comfort.low)
            sc -= (prof.comfort.low - p) * 0.45;
        if (p > prof.comfort.high)
            sc -= (p - prof.comfort.high) * 0.45;
        if (isLast && endWish >= 0)
            sc += pitchClass (p) == pitchClass (endWish) ? 4.0 : 0.0;
        cands.push_back (p);
        w.push_back (std::exp (sc / 0.9));
    }
    if (cands.empty())
        return nearestInSet (target, tones, prof.range.low, prof.range.high);
    return cands[c.rng.pick (w)];
}

struct Motif
{
    std::vector<Slot> rhythm; // relative to the motif's start
    std::vector<int> steps;   // key-scale degree steps between consecutive notes
    bool valid = false;
};

void writeLead (Ctx& c, std::vector<Ev>& out)
{
    auto& prof = c.prof;
    auto& rng = c.rng;
    const double phraseBeats = std::min (4.0, (double) c.s.bars) * c.bpb;
    const int nPh = std::max (1, (int) std::ceil (c.total / phraseBeats - 1e-9));
    const int mid = (prof.comfort.low + prof.comfort.high) / 2;
    LineState st;
    st.cur = nearestInSet (mid - 2, c.tonesAt (0.0), prof.comfort.low, prof.comfort.high);
    Motif motif;
    double prevEnd = 0.0;

    for (int ph = 0; ph < nPh; ++ph)
    {
        const double ps = ph * phraseBeats, pe = std::min (c.total, ps + phraseBeats);
        const bool last = ph == nPh - 1;
        const int role = last ? 3 : ph % 3;

        // Where the phrase starts and stops.
        std::vector<double> ew;
        for (const auto& e : prof.entries)
            ew.push_back (e.second);
        double entry = ps + prof.entries[rng.pick (ew)].first;
        if (ph == 0)
            entry = ps + (rng.chance (0.6) ? 0.0 : prof.entries[rng.pick (ew)].first);
        else if (rng.chance (prof.pickup) && ps - prevEnd >= 1.5)
            entry = ps - (rng.chance (0.5) ? 0.5 : 1.0); // pickup into the phrase
        double end = pe;
        if (! last)
        {
            double rest = rng.range (prof.restMin, prof.restMax) * c.bpb;
            rest = std::max (0.5, std::round (rest * 2.0) / 2.0);
            end = pe - rest;
        }
        double tail = std::round (rng.range (prof.tailMin, prof.tailMax) * 2.0) / 2.0;
        if (last)
            tail = std::max (tail, std::min (c.bpb, 3.0));
        double tailStart = std::floor (end - tail + 1e-9);
        if (tailStart <= entry + 1.0)
            tailStart = std::floor (entry + 1.0 + 1e-9);
        if (last)
            end = c.total;

        // Rhythm: the motif (or part of it) first, then free.
        std::vector<Slot> slots;
        double t = entry;
        if (motif.valid && ! motif.rhythm.empty())
        {
            const double frag = role == 2 ? c.bpb / 2.0 : c.bpb;
            int reps = role == 2 ? 2 : 1;
            for (int r = 0; r < reps; ++r)
            {
                double mlen = 0.0;
                for (const auto& sl : motif.rhythm)
                    if (sl.start < frag - 1e-9)
                        mlen = std::max (mlen, sl.start + sl.dur);
                if (t + mlen > tailStart - 0.5)
                    break;
                int noteIdx = 0;
                for (const auto& sl : motif.rhythm)
                    if (sl.start < frag - 1e-9)
                    {
                        Slot m { t + sl.start, std::min (sl.dur, frag - sl.start), sl.rest, sl.cell, sl.cellPos, sl.cellSize };
                        if (! sl.rest && noteIdx <= (int) motif.steps.size())
                        {
                            m.motifNote = noteIdx++;
                            m.motifRep = r;
                        }
                        slots.push_back (m);
                    }
                t += std::max (mlen, frag);
            }
        }
        fillRhythm (c, t, tailStart, slots);
        slots.push_back ({ tailStart, end - tailStart, false, -1, 0, 1 });

        // Pitches
        const int phrasePeak = role == 0 ? mid + 4 : role == 1 ? mid + 6 : role == 2 ? mid + 9 : prof.comfort.high - 1;
        const int base = mid - 2;
        const int resolve = nearestInSet (prof.comfort.low + (mid - prof.comfort.low) / 2, { pitchClass (c.tonic) }, prof.comfort.low, mid + 2);
        int endWish = -1;
        if (last)
        {
            const auto& lastChord = c.chords.back().symbol.chord;
            endWish = c.h.scaleOnly || lastChord.root == c.tonic ? c.tonic : lastChord.root;
        }
        else if (role == 1)
            endWish = c.chords[c.chordIndexAt (tailStart)].symbol.chord.root;
        else if (role == 0)
        {
            const auto tones = c.tonesAt (tailStart);
            endWish = tones.size() > 1 ? tones[1] : tones[0]; // ends on the 3rd: a question
        }

        std::vector<Ev> phraseEvs;
        int momentum = 0;
        int lickPitch = -1;
        const int sequenceShift = role == 1 ? (rng.chance (0.5) ? 1 : -1) : role == 2 ? 1 : 2;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            const auto& sl = slots[i];
            if (sl.rest || sl.dur <= 1e-6)
                continue;
            Ev e;
            e.start = sl.start;
            e.dur = sl.dur;
            e.strength = c.strengthAt (sl.start);
            e.phrase = ph;
            e.role = role;
            e.phraseU = std::clamp ((sl.start - entry) / std::max (1.0, end - entry), 0.0, 1.0);
            e.cell = sl.cell;
            e.cellPos = sl.cellPos;
            e.cellSize = sl.cellSize;
            const bool isLast = i + 1 == slots.size();
            e.phraseEnd = isLast;
            e.finalNote = isLast && last;
            e.phraseStart = phraseEvs.empty();

            // Contour target
            double target;
            const double u = e.phraseU;
            if (role == 3)
            {
                if (u < 0.45)
                    target = base + (phrasePeak - base) * std::sin (3.14159265 * 0.5 * u / 0.45);
                else
                    target = phrasePeak + (resolve - phrasePeak) * ((u - 0.45) / 0.55);
            }
            else
                target = base + (phrasePeak - base) * std::sin (3.14159265 * std::pow (u, 0.85));

            int pitch;
            if (st.forceNext >= 0)
            {
                pitch = st.forceNext;
                st.forceNext = -1;
            }
            else if (sl.motifNote == 0)
            {
                // The motif again, starting on a chord tone moved up or down the scale (a sequence).
                const int around = std::clamp ((int) std::lround (target), prof.comfort.low, prof.comfort.high);
                const int shifted = pitchOfDegree (degreeOf (around, c.keySorted) + sl.motifRep * sequenceShift, c.keySorted);
                pitch = nearestInSet (shifted, c.tonesAt (sl.start), prof.range.low, prof.range.high);
            }
            else if (sl.motifNote > 0)
            {
                const int step = motif.steps[(size_t) (sl.motifNote - 1)];
                pitch = pitchOfDegree (degreeOf (st.cur, c.keySorted) + step, c.keySorted);
                if (e.strength == 2 && ! hasPc (c.tonesAt (sl.start), pitch))
                    pitch = nearestInSet (pitch, c.tonesAt (sl.start), prof.range.low, prof.range.high);
                else if (! hasPc (c.scaleAt (sl.start), pitch))
                    pitch = nearestInSet (pitch, c.scaleAt (sl.start), prof.range.low, prof.range.high);
                pitch = std::clamp (pitch, prof.range.low, prof.range.high);
            }
            else if (prof.repeatLick > 0.0 && sl.cellSize >= 4 && sl.cellPos > 0 && lickPitch >= 0)
            {
                // Repeated-note lick: alternate the first note with its neighbour above.
                pitch = (sl.cellPos % 2 == 0) ? lickPitch : pitchOfDegree (degreeOf (lickPitch, c.keySorted) + 1, c.keySorted);
                if (! hasPc (c.scaleAt (sl.start), pitch))
                    pitch = lickPitch;
            }
            else
            {
                pitch = choosePitch (c, e, (int) std::lround (target), st, momentum, isLast, endWish);
                // Chromatic approach into the next strong note.
                if (! isLast && e.strength == 0 && e.dur <= 0.5 + 1e-9 && i + 1 < slots.size() && ! slots[i + 1].rest
                    && c.strengthAt (slots[i + 1].start) >= 1 && rng.chance (prof.chromatic))
                {
                    const int nextTarget = nearestInSet (pitch, c.tonesAt (slots[i + 1].start), prof.range.low + 1, prof.range.high - 1);
                    const int approach = rng.chance (0.7) ? nextTarget - 1 : pitchOfDegree (degreeOf (nextTarget, c.keySorted) + 1, c.keySorted);
                    if (approach != st.cur && std::abs (approach - st.cur) <= prof.maxLeap)
                    {
                        pitch = approach;
                        st.forceNext = nextTarget;
                    }
                }
            }
            if (prof.repeatLick > 0.0 && sl.cellSize >= 4 && sl.cellPos == 0)
                lickPitch = rng.chance (prof.repeatLick) ? pitch : -1;
            if (e.finalNote) // home note, without a big drop from where the line is
                pitch = nearestInSet (std::max (resolve, st.cur - 5), { pitchClass (endWish) }, prof.comfort.low, prof.comfort.high);

            e.pitch = std::clamp (pitch, prof.range.low, prof.range.high);
            const int interval = e.pitch - st.cur;
            if (interval != 0)
                momentum = interval > 0 ? 1 : -1;
            if (std::abs (interval) >= 3 && ! (e.dur < 0.4))
                momentum = 0;
            st.lastInterval = interval;
            st.cur = e.pitch;
            phraseEvs.push_back (e);
        }

        // The first phrase's opening bar becomes the motif.
        if (ph == 0 && ! phraseEvs.empty())
        {
            motif.rhythm.clear();
            motif.steps.clear();
            int prevDeg = 0;
            bool first = true;
            for (const auto& sl : slots)
            {
                if (sl.start >= entry + c.bpb - 1e-9 || sl.start >= tailStart - 1e-9)
                    break;
                motif.rhythm.push_back ({ sl.start - entry, sl.dur, sl.rest, sl.cell, sl.cellPos, sl.cellSize });
            }
            for (const auto& e : phraseEvs)
            {
                if (e.start >= entry + c.bpb - 1e-9 || e.start >= tailStart - 1e-9)
                    break;
                const int dg = degreeOf (e.pitch, c.keySorted);
                if (! first)
                    motif.steps.push_back (dg - prevDeg);
                prevDeg = dg;
                first = false;
            }
            motif.valid = motif.rhythm.size() >= 2 && ! motif.steps.empty();
        }
        if (! phraseEvs.empty())
            prevEnd = phraseEvs.back().start + phraseEvs.back().dur;
        out.insert (out.end(), phraseEvs.begin(), phraseEvs.end());
    }
}

// ---- Ornaments and idioms -------------------------------------------------------------------------

void addGrace (std::vector<Ev>& add, const Ev& target, int pitch, double gdur)
{
    Ev g = target;
    g.part = 2;
    g.pitch = pitch;
    g.start = target.start - gdur;
    g.dur = gdur;
    g.strength = 0;
    g.phraseStart = g.phraseEnd = g.finalNote = false;
    g.doubleStop = false;
    add.push_back (g);
}

void ornament (Ctx& c, std::vector<Ev>& lead)
{
    auto& prof = c.prof;
    auto& rng = c.rng;
    const auto inst = c.s.instrument;
    std::vector<Ev> add;
    std::vector<Ev> result;
    for (size_t i = 0; i < lead.size(); ++i)
    {
        Ev e = lead[i];
        const Ev* prev = (i > 0 && lead[i - 1].phrase == e.phrase) ? &lead[i - 1] : nullptr;
        const double room = prev != nullptr ? e.start - prev->start : 1.0;
        const auto& scale = c.scaleAt (e.start);
        const auto& tones = c.tonesAt (e.start);

        // Grace notes, slides and bends before longer notes.
        if (e.dur >= 0.5 - 1e-9 && room >= 0.4 && e.start >= 0.25 && ! e.finalNote)
        {
            const int leap = prev != nullptr ? e.pitch - prev->pitch : 0;
            if ((inst == Instrument::violin || inst == Instrument::cello) && leap >= 5 && rng.chance (prof.slide))
            {
                if (inst == Instrument::violin)
                {
                    addGrace (add, e, e.pitch - 2, 0.14);
                    add.back().start = e.start - 0.14;
                    add.back().dur = 0.07;
                    addGrace (add, e, e.pitch - 1, 0.07);
                }
                else
                    addGrace (add, e, nearestInSet (e.pitch - 2, scale, e.pitch - 2, e.pitch - 1), 0.1); // portamento
            }
            else if (rng.chance (prof.grace * (e.dur >= 1.0 ? 1.4 : 0.8)))
            {
                int g;
                if (inst == Instrument::guitar)
                    g = rng.chance (0.5) ? e.pitch - 2 : e.pitch - 1; // bend or slide up into it
                else if (inst == Instrument::piano)
                    g = e.pitch - 1; // crushed note
                else
                    g = rng.chance (0.6) ? pitchOfDegree (degreeOf (e.pitch, c.keySorted) + 1, c.keySorted) : e.pitch - 1;
                if (g != e.pitch && g >= prof.range.low && g <= prof.range.high)
                    addGrace (add, e, g, inst == Instrument::guitar ? 0.08 : inst == Instrument::piano ? 0.05 : 0.1);
            }
        }

        // Trills on long violin notes.
        if (inst == Instrument::violin && e.dur >= 2.0 - 1e-9 && ! e.finalNote && rng.chance (prof.trill))
        {
            const int upper = pitchOfDegree (degreeOf (e.pitch, c.keySorted) + 1, c.keySorted);
            const double trillLen = std::floor (e.dur * 0.6 * 8.0) / 8.0;
            const double step = 1.0 / 8.0;
            int k = 0;
            for (double t = e.start; t < e.start + trillLen - 1e-9; t += step, ++k)
            {
                Ev tr = e;
                tr.start = t;
                tr.dur = step;
                tr.pitch = (k % 2 == 0) ? e.pitch : upper;
                tr.trill = true;
                tr.part = k == 0 ? 0 : 2;
                tr.phraseEnd = false;
                result.push_back (tr);
            }
            e.start += trillLen;
            e.dur -= trillLen;
            e.phraseStart = false;
            e.part = 2;
            e.trill = true;
        }
        result.push_back (e);

        // Double stops.
        const bool ds = (inst == Instrument::violin || inst == Instrument::cello) ? (e.phraseEnd && rng.chance (prof.doubleStop))
                      : inst == Instrument::guitar ? (e.strength >= 1 && e.dur >= 0.5 - 1e-9 && rng.chance (prof.doubleStop))
                      : false;
        if (ds)
        {
            std::vector<int> intervals = inst == Instrument::violin ? std::vector<int> { 8, 9, 3, 4 }
                                       : inst == Instrument::cello ? std::vector<int> { 7, 8, 9 }
                                                                   : std::vector<int> { 5, 3, 4 };
            for (int iv : intervals)
            {
                const int lower = e.pitch - iv;
                const bool ok = inst == Instrument::guitar ? hasPc (scale, lower) : hasPc (tones, lower);
                if (ok && lower >= instrumentRange (inst).low)
                {
                    Ev d = e;
                    d.pitch = lower;
                    d.doubleStop = true;
                    d.trill = false;
                    d.part = 0;
                    result.push_back (d);
                    break;
                }
            }
        }

        // Piano right hand: octaves at the climax, 3rds / 6ths under long notes, a chord to finish.
        if (inst == Instrument::piano)
        {
            auto addUnder = [&] (int p) {
                if (p < 48)
                    return;
                Ev d = e;
                d.pitch = p;
                d.doubleStop = true;
                result.push_back (d);
            };
            if (e.finalNote)
            {
                int below = e.pitch;
                for (int k = 0; k < 2; ++k)
                {
                    int p = below - 1;
                    while (p > below - 9 && ! hasPc (tones, p))
                        --p;
                    if (hasPc (tones, p))
                    {
                        addUnder (p);
                        below = p;
                    }
                }
            }
            else if (e.role == 3 && e.phraseU < 0.5 && e.dur >= 0.5 - 1e-9 && rng.chance (prof.octaves))
                addUnder (e.pitch - 12);
            else if ((e.role == 1 || e.role == 2) && e.dur >= 1.0 - 1e-9 && rng.chance (prof.harmonise))
            {
                for (int iv : { 3, 4, 8, 9 })
                    if (hasPc (tones, e.pitch - iv))
                    {
                        addUnder (e.pitch - iv);
                        break;
                    }
            }
        }

        // Guitar ghost notes.
        if (inst == Instrument::guitar && e.strength == 0 && e.dur <= 0.26 && ! e.phraseEnd && rng.chance (prof.ghost))
            result.back().ghost = true;
    }

    // Graces steal time from the note before them.
    for (const auto& g : add)
        result.push_back (g);
    std::stable_sort (result.begin(), result.end(), [] (const Ev& a, const Ev& b) { return a.start < b.start - 1e-9; });
    lead.swap (result);
}

// Sounding lengths: slurred strings, crisp guitar, piano in between.
void articulate (Ctx& c, std::vector<Ev>& evs)
{
    auto& rng = c.rng;
    const auto inst = c.s.instrument;
    // Next onset of a lead (single-line) note after each note.
    std::vector<size_t> line;
    for (size_t i = 0; i < evs.size(); ++i)
        if (evs[i].part != 1 && ! evs[i].doubleStop)
            line.push_back (i);
    for (size_t k = 0; k < line.size(); ++k)
    {
        auto& e = evs[line[k]];
        const Ev* next = k + 1 < line.size() ? &evs[line[k + 1]] : nullptr;
        const double gap = next != nullptr ? next->start - (e.start + e.dur) : 99.0;
        double len = e.dur;
        if (c.prof.legato)
        {
            if (next != nullptr && gap < 0.26 && ! e.phraseEnd)
                len = next->start - e.start + c.prof.overlap; // slur into the next note
            else
                len = e.dur * 0.96;
            if (e.role == 2 && e.dur <= 1.0 && e.dur >= 0.5 && ! e.phraseEnd && e.part == 0 && rng.chance (0.15))
                len = e.dur * 0.55; // a detached (detache / spiccato) note now and then
        }
        else if (inst == Instrument::piano)
            len = e.phraseEnd ? e.dur * 0.98 : e.dur * (e.dur <= 0.26 ? 0.85 : 0.93);
        else // guitar
        {
            if (e.ghost)
                len = e.dur * 0.4;
            else if (e.dur >= 1.0 || e.phraseEnd)
                len = e.dur * 0.95;
            else
                len = e.dur * rng.range (0.62, 0.9);
        }
        e.length = std::max (0.04, len);
    }
    for (auto& e : evs)
        if (e.length < 0.0)
            e.length = e.part == 1 ? e.dur * 0.97 : (c.prof.legato ? e.dur * 0.96 : e.dur * 0.9);
    // Double stops end with the note they sit under.
    for (auto& e : evs)
        if (e.doubleStop)
            for (const auto& m : evs)
                if (! m.doubleStop && m.part != 1 && std::abs (m.start - e.start) < 1e-6)
                    e.length = std::min (m.length, e.dur);
}

// ---- Piano left hand ----------------------------------------------------------------------------

std::vector<int> leftHandVoicing (const Chord& chord, const std::vector<int>& prev, int lo, int hi)
{
    // Shell / rootless voicing: 3rd, 7th (or 5th), and a colour tone, voice-led from the previous one.
    std::set<int> pcs;
    for (int i : chord.intervals)
        pcs.insert (pitchClass (i));
    std::vector<int> wanted;
    auto pick = [&] (std::initializer_list<int> opts) {
        for (int o : opts)
            if (pcs.count (o))
            {
                wanted.push_back (o);
                return;
            }
    };
    pick ({ 4, 3, 5, 2 });      // third (or sus)
    pick ({ 10, 11, 9 });       // seventh (or sixth)
    if (wanted.size() < 2)
        pick ({ 7, 6, 8 });     // fifth for triads
    pick ({ 2, 1, 3, 9, 7 });   // a colour: 9th, or the fifth
    std::vector<int> out;
    std::set<int> used;
    for (int iv : wanted)
    {
        const int pc = pitchClass (chord.root + iv);
        if (! used.insert (pc).second)
            continue;
        // Nearest to the previous voicing's centre.
        double centre = prev.empty() ? (lo + hi) / 2.0 : 0.0;
        if (! prev.empty())
        {
            for (int p : prev)
                centre += p;
            centre /= (double) prev.size();
        }
        int best = -1;
        double bestD = 1e9;
        for (int p = lo; p <= hi; ++p)
            if (pitchClass (p) == pc && std::abs (p - centre) < bestD)
            {
                bestD = std::abs (p - centre);
                best = p;
            }
        if (best >= 0)
            out.push_back (best);
    }
    std::sort (out.begin(), out.end());
    out.erase (std::unique (out.begin(), out.end()), out.end());
    // Avoid a cluster of seconds at the bottom of the voicing.
    if (out.size() >= 2 && out[1] - out[0] <= 1)
        out[0] -= 12;
    if (! out.empty() && out.front() < lo - 4)
        for (auto& p : out)
            if (p < lo - 4)
                p += 12;
    std::sort (out.begin(), out.end());
    return out;
}

void writeLeftHand (Ctx& c, std::vector<Ev>& out, std::vector<ControllerEvent>& cc)
{
    auto& rng = c.rng;
    const double phraseBeats = std::min (4.0, (double) c.s.bars) * c.bpb;
    std::vector<int> prevVoicing;
    // One pattern per phrase: held shells, comping, broken chords, block chords.
    static const int patterns[3][4] { { 0, 0, 2, 0 }, { 0, 1, 2, 3 }, { 1, 2, 2, 3 } };
    for (size_t ci = 0; ci < c.chords.size(); ++ci)
    {
        const auto& span = c.chords[ci];
        // A span can cover several phrases (scale mode): split it at phrase starts.
        for (double segStart = span.start; segStart < span.end() - 1e-9;)
        {
            const int ph = (int) std::floor (segStart / phraseBeats + 1e-9);
            const double segEnd = std::min (span.end(), (ph + 1) * phraseBeats);
            const bool lastPhrase = segEnd >= c.total - 1e-9 && (int) std::floor ((c.total - 1e-9) / phraseBeats) == ph;
            int pat = patterns[std::clamp (c.s.density, 0, 2)][std::min (3, ph % 4 == 3 || lastPhrase ? 3 : ph % 4)];
            if (lastPhrase && segEnd >= c.total - 1e-9 && segEnd - segStart <= c.bpb + 1e-9)
                pat = 4; // the final chord
            const auto& chord = span.symbol.chord;
            const int bassPc = span.symbol.bass >= 0 ? span.symbol.bass : chord.root;
            int bass = 36 + pitchClass (bassPc - 36);
            if (bass > 47)
                bass -= 12;
            auto voicing = leftHandVoicing (chord, prevVoicing, 48, 62);
            prevVoicing = voicing;

            auto addChord = [&] (double at, double dur, bool withBass, double velScale) {
                int idx = 0;
                const int n = (int) voicing.size() + (withBass ? 1 : 0);
                if (withBass)
                {
                    Ev b;
                    b.start = at;
                    b.dur = dur;
                    b.pitch = bass;
                    b.part = 1;
                    b.lhVoice = idx++;
                    b.lhVoices = n;
                    b.strength = c.strengthAt (at);
                    b.phrase = ph;
                    b.accent = velScale > 1.0;
                    out.push_back (b);
                }
                for (int p : voicing)
                {
                    Ev v;
                    v.start = at;
                    v.dur = dur;
                    v.pitch = p;
                    v.part = 1;
                    v.lhVoice = idx++;
                    v.lhVoices = n;
                    v.strength = c.strengthAt (at);
                    v.phrase = ph;
                    v.accent = velScale > 1.0;
                    out.push_back (v);
                }
            };

            const double len = segEnd - segStart;
            bool pedal = false;
            switch (pat)
            {
                case 0: // held shell voicing with the bass
                    addChord (segStart, len, true, 1.0);
                    pedal = true;
                    break;
                case 1: // comping: on the beat and the "and" of 2, per bar
                    for (double b = segStart; b < segEnd - 1e-9; b += c.bpb)
                    {
                        const double barLen = std::min (c.bpb, segEnd - b);
                        addChord (b, std::min (1.5, barLen), true, 1.0);
                        if (barLen > 2.0 && rng.chance (0.85))
                            addChord (b + 1.5, std::min (1.0, barLen - 1.5), false, 1.05);
                        else if (barLen >= 3.0)
                            addChord (b + 2.0, 1.0, false, 1.0);
                    }
                    break;
                case 2: // broken chord in 8ths: bass, 5th, 10th, 5th ...
                {
                    std::vector<int> arp { bass, bass + 7, voicing.empty() ? bass + 12 : voicing.back(), bass + 7 };
                    if (! voicing.empty())
                        arp = { bass, bass + 7, voicing.front() + (voicing.front() < bass + 9 ? 12 : 0), voicing.back(), voicing.front() + (voicing.front() < bass + 9 ? 12 : 0), bass + 7 };
                    // fifth may not be in the chord (dim, aug, b5)
                    std::set<int> pcs;
                    for (int i : chord.intervals)
                        pcs.insert (pitchClass (i));
                    const int fifthIv = pcs.count (7) ? 7 : pcs.count (6) ? 6 : pcs.count (8) ? 8 : 7;
                    for (auto& p : arp)
                        if (p == bass + 7)
                            p = bass + fifthIv;
                    int k = 0;
                    for (double t = segStart; t < segEnd - 1e-9; t += 0.5, ++k)
                    {
                        Ev v;
                        v.start = t;
                        v.dur = std::min (0.5, segEnd - t);
                        v.pitch = arp[(size_t) k % arp.size()];
                        v.part = 1;
                        v.lhVoice = k % (int) arp.size() == 0 ? 0 : 1;
                        v.lhVoices = 2;
                        v.strength = c.strengthAt (t);
                        v.phrase = ph;
                        out.push_back (v);
                    }
                    pedal = true;
                    break;
                }
                case 3: // block chords on 1 and 3, with a push into the next chord
                    for (double b = segStart; b < segEnd - 1e-9; b += c.bpb)
                    {
                        const double barLen = std::min (c.bpb, segEnd - b);
                        addChord (b, std::min (2.0, barLen) - 0.1, true, 1.1);
                        if (barLen >= 3.0)
                            addChord (b + 2.0, std::min (1.5, barLen - 2.0), false, 1.0);
                    }
                    pedal = false;
                    break;
                default: // final chord, held to the end
                    addChord (segStart, len, true, 1.0);
                    pedal = true;
                    break;
            }
            if (pedal)
            {
                if (segStart > 0.05)
                    cc.push_back ({ segStart - 0.02, 64, 0 });
                cc.push_back ({ segStart + 0.06, 64, 127 });
            }
            else
                cc.push_back ({ segStart, 64, 0 });
            segStart = segEnd;
        }
    }
    cc.push_back ({ c.total - 0.01, 64, 0 });
}

// ---- Humanise --------------------------------------------------------------------------------------

double swingWarp (double beat, double swing)
{
    if (swing <= 1e-6)
        return beat;
    const double b = std::floor (beat + 1e-9);
    const double p = beat - b;
    const double s = swing / 6.0; // full swing moves the off-beat 8th to the last triplet
    const double mid = 0.5 + s;
    const double q = p <= 0.5 ? p * (mid / 0.5) : mid + (p - 0.5) * ((1.0 - mid) / 0.5);
    return b + q;
}

Performance humanise (Ctx& c, std::vector<Ev>& evs, std::vector<ControllerEvent> cc)
{
    auto& rng = c.rng;
    const auto inst = c.s.instrument;
    const double hum = std::clamp (c.s.humanize, 0.0, 1.0);
    const int mid = (c.prof.comfort.low + c.prof.comfort.high) / 2;
    Performance perf;

    // Chords rolled slightly: notes that start together on the left hand.
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) {
        if (std::abs (a.start - b.start) > 1e-9)
            return a.start < b.start;
        return a.pitch < b.pitch;
    });

    double prevShift = 0.0;
    for (size_t i = 0; i < evs.size(); ++i)
    {
        const auto& e = evs[i];
        // ---- Velocity
        double v = e.part == 1 ? c.prof.velBase - 14.0 : c.prof.velBase;
        const double inten = c.intensity (e.start);
        v += (inten - 0.55) * 34.0;
        v += e.strength == 2 ? 8.0 : e.strength == 1 ? 3.0 : (e.dur <= 0.26 ? -6.0 : -2.0);
        if (e.part != 1)
        {
            v += (e.pitch - mid) * 0.55;                          // lines get louder as they climb
            v += 6.0 * std::sin (3.14159265 * e.phraseU) - 2.0;   // each phrase swells and relaxes
            if (e.phraseStart) v += 3.0;
            if (e.phraseEnd && ! e.finalNote) v -= 7.0;
            if (e.finalNote) v -= 2.0;
            if (e.dur >= 1.5 && c.prof.legato) v += 3.0;
            if (inst == Instrument::guitar && e.strength == 0 && e.dur >= 0.75) v += 7.0; // syncopated push
            if (e.cellSize >= 3 && e.cellPos == 0) v += 3.0;      // first note of a group
        }
        else
        {
            v -= e.lhVoices > 1 && e.lhVoice > 0 && e.lhVoice < e.lhVoices - 1 ? 7.0 : 0.0; // inner voices under
            if (e.lhVoice == 0) v += 3.0;                                                   // the bass
            if (e.accent) v += 5.0;
        }
        if (e.part == 2) v -= e.trill ? 8.0 : 12.0;
        if (e.doubleStop) v -= 6.0;
        if (e.ghost) v = 30.0 + 10.0 * rng.uniform();
        v += rng.gauss() * (2.0 + 6.0 * hum);
        int vel = (int) std::lround (std::clamp (v, 18.0, 124.0));

        // ---- Timing
        double start = swingWarp (e.start, c.s.swing);
        const double end = swingWarp (e.start + e.length, c.s.swing);
        double length = std::max (0.03, end - start);
        double shift = 0.0;
        if (hum > 0.0)
        {
            // A little drift that carries from note to note (players lean), plus jitter.
            const double sd = c.prof.timingSd * hum;
            shift = 0.55 * prevShift + rng.gauss() * sd + c.prof.lateBias * hum;
            shift = std::clamp (shift, -3.0 * c.prof.timingSd, 3.0 * c.prof.timingSd);
            if (e.part == 2)
                shift *= 0.3;
            prevShift = shift;
            if (e.part == 1 && e.lhVoices > 1)
                shift += e.lhVoice * (0.004 + 0.008 * hum) + rng.gauss() * 0.003 * hum; // rolled chord
            if (e.doubleStop)
                shift += (inst == Instrument::guitar ? -0.012 : 0.006) * hum + rng.gauss() * 0.002;
            if (! c.prof.legato)
                length *= 1.0 + rng.gauss() * 0.05 * hum;
        }
        start = std::max (0.0, start + shift);
        length = std::max (0.03, std::min (length, c.total + 0.5 - start));
        Note n;
        n.pitch = e.pitch;
        n.start = start;
        n.length = length;
        n.velocity = vel;
        n.part = e.part;
        perf.notes.push_back (n);
    }

    std::stable_sort (perf.notes.begin(), perf.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    // No two neighbouring notes of a part with exactly the same velocity.
    for (int part : { 0, 1, 2 })
    {
        int prev = -1;
        for (auto& n : perf.notes)
            if (n.part == part)
            {
                if (n.velocity == prev)
                    n.velocity = std::clamp (n.velocity + (rng.chance (0.5) ? 1 : -1) * rng.integer (1, 3), 1, 127);
                prev = n.velocity;
            }
    }
    // Slurs overlap the next note by a hair, whatever the timing nudges did.
    if (c.prof.legato)
        for (size_t i = 0; i < perf.notes.size(); ++i)
        {
            auto& n = perf.notes[i];
            if (n.part == 1)
                continue;
            for (size_t j = i + 1; j < perf.notes.size(); ++j)
                if (perf.notes[j].part != 1 && perf.notes[j].start > n.start + 0.03)
                {
                    if (n.end() > perf.notes[j].start + c.prof.overlap)
                        n.length = std::max (0.03, perf.notes[j].start + c.prof.overlap - n.start);
                    break;
                }
        }
    // The same key never overlaps itself (a host would cut the second note short);
    // the same key twice at once (a doubled note) plays once.
    for (size_t i = 0; i < perf.notes.size(); ++i)
        for (size_t j = i + 1; j < perf.notes.size() && perf.notes[j].start < perf.notes[i].end() + 1e-9; ++j)
            if (perf.notes[j].pitch == perf.notes[i].pitch)
            {
                if (perf.notes[j].start - perf.notes[i].start < 0.05)
                {
                    perf.notes[i].length = std::max (perf.notes[i].length, perf.notes[j].end() - perf.notes[i].start);
                    perf.notes[i].velocity = std::max (perf.notes[i].velocity, perf.notes[j].velocity);
                    perf.notes.erase (perf.notes.begin() + (long) j);
                    --j;
                    continue;
                }
                perf.notes[i].length = std::max (0.02, perf.notes[j].start - perf.notes[i].start - 0.01);
                break;
            }
    // A mono line never runs backwards in time after the nudges.
    for (size_t i = 1; i < perf.notes.size(); ++i)
        if (perf.notes[i].start < perf.notes[i - 1].start)
            perf.notes[i].start = perf.notes[i - 1].start;

    // ---- Strings: dynamics (mod wheel) and expression follow the phrases.
    if (c.prof.legato)
    {
        std::vector<const Ev*> line;
        for (const auto& e : evs)
            if (e.part == 0 && ! e.doubleStop)
                line.push_back (&e);
        int last1 = -1, last11 = -1;
        size_t li = 0;
        for (double t = 0.0; t < c.total - 1e-9; t += 0.25)
        {
            while (li + 1 < line.size() && line[li + 1]->start <= t + 1e-9)
                ++li;
            const Ev* cur = (! line.empty() && line[li]->start <= t + 1e-9 && line[li]->start + std::max (line[li]->length, line[li]->dur) > t) ? line[li] : nullptr;
            const double inten = c.intensity (t);
            double val;
            if (cur == nullptr)
                val = 34.0 + inten * 18.0;
            else
            {
                const double u = (t - cur->start) / std::max (0.25, cur->dur);
                val = 44.0 + inten * 60.0 + 10.0 * std::sin (3.14159265 * cur->phraseU);
                if (cur->dur >= 1.5)
                    val += 12.0 * std::sin (3.14159265 * std::clamp (u, 0.0, 1.0)) - 4.0; // swell on long bows
                if (cur->phraseEnd)
                    val -= 22.0 * std::clamp (u, 0.0, 1.0);                       // phrase tails fade
            }
            const int v1 = (int) std::lround (std::clamp (val, 20.0, 127.0));
            const int v11 = (int) std::lround (std::clamp (val * 0.6 + 50.0, 40.0, 127.0));
            if (last1 < 0 || std::abs (v1 - last1) >= 2)
            {
                cc.push_back ({ swingWarp (t, c.s.swing), 1, v1 });
                last1 = v1;
            }
            if (last11 < 0 || std::abs (v11 - last11) >= 2)
            {
                cc.push_back ({ swingWarp (t, c.s.swing), 11, v11 });
                last11 = v11;
            }
        }
    }
    std::stable_sort (cc.begin(), cc.end(), [] (const ControllerEvent& a, const ControllerEvent& b) { return a.beat < b.beat; });
    for (auto& e : cc)
        e.beat = std::max (0.0, e.beat);
    perf.controllers = cc;
    return perf;
}

std::vector<Note> backingFor (Ctx& c)
{
    std::vector<Note> out;
    std::vector<int> prev;
    for (const auto& span : c.chords)
    {
        const auto& chord = span.symbol.chord;
        const double barLen = c.h.scaleOnly ? std::min (span.length, 4.0 * c.bpb) : span.length;
        for (double t = span.start; t < span.end() - 1e-9; t += barLen)
        {
            const double len = std::min (barLen, span.end() - t);
            // Close voicing around middle C, voice-led.
            std::vector<int> voicing;
            for (int pc : chordPitchClasses (chord))
            {
                const double centre = prev.empty() ? 58.0 : (double) (prev.front() + prev.back()) / 2.0;
                int best = 52, bestD = 999;
                for (int p = 50; p <= 67; ++p)
                    if (pitchClass (p) == pc && std::abs (p - (int) centre) < bestD)
                    {
                        bestD = std::abs (p - (int) centre);
                        best = p;
                    }
                voicing.push_back (best);
                if (voicing.size() >= 4)
                    break;
            }
            std::sort (voicing.begin(), voicing.end());
            voicing.erase (std::unique (voicing.begin(), voicing.end()), voicing.end());
            prev = voicing;
            const int bassPc = span.symbol.bass >= 0 ? span.symbol.bass : chord.root;
            int bass = 36 + pitchClass (bassPc - 36);
            if (bass > 45)
                bass -= 12;
            out.push_back ({ bass, t, len - 0.02, 64, 1 });
            int k = 0;
            for (int p : voicing)
                out.push_back ({ p, t, len - 0.02, 56 + (k++ % 2) * 3, 1 });
        }
    }
    return out;
}
} // namespace

// ---- Entry point -----------------------------------------------------------------------------------

Performance improvise (const Harmony& harmony, const ImproSettings& settings)
{
    Ctx c (harmony, settings);
    std::vector<Ev> evs;
    writeLead (c, evs);
    ornament (c, evs);
    std::vector<ControllerEvent> cc;
    if (settings.instrument == Instrument::piano)
        writeLeftHand (c, evs, cc);
    articulate (c, evs);
    auto perf = humanise (c, evs, cc);
    perf.backing = backingFor (c);
    perf.chords = c.chords;
    perf.lengthBeats = c.total;

    int vmin = 127, vmax = 0;
    for (const auto& n : perf.notes)
    {
        vmin = std::min (vmin, n.velocity);
        vmax = std::max (vmax, n.velocity);
    }
    perf.summary = std::string (instrumentName (settings.instrument)) + ", " + std::to_string (settings.bars) + " bars, "
                 + std::to_string (perf.notes.size()) + " notes, velocity " + std::to_string (vmin) + "-" + std::to_string (vmax);
    return perf;
}

} // namespace imp
