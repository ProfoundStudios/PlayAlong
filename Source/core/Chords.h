// Chord symbols and progressions: parses what you type ("Dm7 G7 | Cmaj7"),
// detects the key, and works out the scale to improvise over on each chord.
// Plain C++17, no JUCE.
#pragma once

#include "Theory.h"

#include <string>
#include <vector>

namespace imp
{
// A chord symbol such as Am7, F#m7b5, Bb7(#9), C/E, Gsus4, Dø, E7alt, C5, C6/9.
struct ChordSymbol
{
    Chord chord;       // root pitch class + intervals above it
    int bass = -1;     // slash bass pitch class, -1 = the root
    std::string text;  // as typed (trimmed)
};

// Returns false (and leaves `out` alone) if `text` is not a chord symbol.
bool parseChordSymbol (const std::string& text, ChordSymbol& out);

// Pitch classes the chord sounds (root first).
std::vector<int> chordPitchClasses (const Chord& c);

// One chord on the timeline. Times in beats (quarter notes).
struct ChordSpan
{
    double start = 0.0, length = 4.0;
    ChordSymbol symbol;
    double end() const noexcept { return start + length; }
};

struct ParsedProgression
{
    std::vector<ChordSpan> chords;
    int bars = 0;
    std::string error; // empty when it parsed
};

// Syntax:
//   "Am7 D7 Gmaj7 Cmaj7"      one chord per bar
//   "Dm7 G7 | Cmaj7 | % |"    bars separated by |, chords inside a bar share it
//                             equally; "%" or "-" or an empty bar repeats the last chord
//   "Am7:2 D7:2"              ":n" holds a chord for n bars (also "Am7 x2")
// Commas and new lines work like spaces.
ParsedProgression parseProgression (const std::string& text, double beatsPerBar);

// Repeats the progression until it fills `totalBeats` (cutting the last chord).
std::vector<ChordSpan> loopToLength (const std::vector<ChordSpan>& chords, double totalBeats);

// The most likely key for a progression (7-note scales only).
Key detectKeyForChords (const std::vector<ChordSpan>& chords);

// The 7-note scale to improvise over one chord in a key: the key's scale with
// the chord's own tones swapped in (so E7 in A minor gives A harmonic minor, D7
// in C gives a raised 4th). Returned as pitch classes, ascending from C.
std::vector<int> chordScale (const Chord& chord, const Key& key);

// Ready-made progressions, written relative to the tonic.
struct ProgressionPreset
{
    const char* name;
    bool minor;
    // Each entry: semitones above the tonic and the chord suffix; "|" starts a new bar.
    const char* pattern; // e.g. "2:m7 7:7 | 0:maj7 | 0:maj7"
};
const std::vector<ProgressionPreset>& progressionPresets();
std::string presetText (const ProgressionPreset& p, int tonic); // e.g. "Dm7 G7 | Cmaj7 | Cmaj7"

} // namespace imp
