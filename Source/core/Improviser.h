// The improvisation engine. Given a chord progression (or just a scale) and an
// instrument, it writes a 16-bar solo in that instrument's idiom, then
// humanises it: phrase-shaped dynamics and accents give every note its own
// velocity, and timing and lengths move off the grid the way a player would.
// Plain C++17, no JUCE. Deterministic for a given seed on every platform.
#pragma once

#include "Chords.h"

#include <cstdint>
#include <string>
#include <vector>

namespace imp
{
enum class Instrument
{
    violin,
    cello,
    piano,
    guitar
};
constexpr int numInstruments = 4;
const char* instrumentName (Instrument i);
const char* instrumentStyleBlurb (Instrument i);

struct Range
{
    int low, high; // MIDI notes
};
Range instrumentRange (Instrument i); // the whole playable range of the part

// Small deterministic random generator (same numbers on every compiler).
class Rng
{
public:
    explicit Rng (uint64_t seed = 1) : state (seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    uint64_t next()
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double uniform() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); } // [0, 1)
    double range (double a, double b) { return a + (b - a) * uniform(); }
    int integer (int a, int b) { return a + (int) (uniform() * (double) (b - a + 1)); } // [a, b]
    bool chance (double p) { return uniform() < p; }
    double gauss(); // mean 0, sd 1
    size_t pick (const std::vector<double>& weights);

private:
    uint64_t state;
    bool haveSpare = false;
    double spare = 0.0;
};

// What to play over.
struct Harmony
{
    Key key;
    bool scaleOnly = false;          // true: improvise on the scale alone (a tonic drone is implied)
    std::vector<ChordSpan> chords;   // when !scaleOnly; looped to fill the solo
};

struct ImproSettings
{
    Instrument instrument = Instrument::violin;
    int density = 1;         // 0 calm, 1 flowing, 2 busy
    double humanize = 0.7;   // 0..1: timing, length and velocity variation
    double swing = 0.0;      // 0..1: 0 straight, 1 full triplet swing on the 8ths
    uint32_t seed = 1;
    int bars = 16;
    double beatsPerBar = 4.0;
};

struct ControllerEvent
{
    double beat;
    int controller; // 1 = mod wheel (string dynamics), 11 = expression, 64 = sustain pedal
    int value;
};

struct Performance
{
    std::vector<Note> notes;              // the solo, sorted by start; Note::part: 0 lead, 1 left hand, 2 grace note
    std::vector<ControllerEvent> controllers;
    std::vector<Note> backing;            // the chords, as a simple pad (preview and "drag chords")
    std::vector<ChordSpan> chords;        // the chords the solo was written over (looped to its length)
    double lengthBeats = 64.0;
    std::string summary;                  // e.g. "Violin, 16 bars, 142 notes, velocity 38-109"
};

Performance improvise (const Harmony& harmony, const ImproSettings& settings);

} // namespace imp
