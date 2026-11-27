// Built-in preview sounds, one per instrument, so you hear the solo in the
// right colour before you drag it into FL Studio. No samples:
//   Violin / Cello  bowed string: band-limited wavetables with a body
//                   resonance, slow bow attack, delayed vibrato, bow noise,
//                   and the expression controller (CC11) and mod wheel (CC1)
//   Piano           the modal piano from RootNoteMaker
//   Guitar          plucked string (Karplus-Strong) with pick position,
//                   damping and a small body
// Plain C++17, no JUCE.
#pragma once

#include "Improviser.h"
#include "PianoSynth.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace imp
{
class BowedSynth
{
public:
    static constexpr int maxVoices = 12;
    static constexpr int tableSize = 2048;

    void prepare (double sampleRate, bool cello);
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);
    void controller (int number, int value); // 1 = dynamics, 11 = expression
    void allNotesOff (bool immediately);
    void render (float* left, float* right, int numSamples); // adds
    int activeVoices() const noexcept;

private:
    struct Voice
    {
        bool active = false, released = false;
        int pitch = 0;
        uint64_t age = 0;
        double phase = 0.0, inc = 0.0;
        double env = 0.0, attackCoef = 0.0, releaseCoef = 0.0, target = 0.0;
        double vibPhase = 0.0, vibDepth = 0.0, time = 0.0;
        double lp = 0.0, lpCoef = 0.0, gain = 0.0;
        double panL = 0.7, panR = 0.7;
        int table = 0;
        uint32_t noise = 1;
        double drift = 0.0;
    };
    double sr = 44100.0;
    bool isCello = false;
    std::vector<std::vector<float>> tables; // one per 3 semitones
    int tableLowPitch = 24;
    std::array<Voice, maxVoices> voices {};
    uint64_t counter = 0;
    double expression = 1.0, expressionTarget = 1.0, dynamics = 1.0, dynamicsTarget = 1.0;
};

class PluckSynth
{
public:
    static constexpr int maxVoices = 12;

    void prepare (double sampleRate);
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);
    void allNotesOff (bool immediately);
    void render (float* left, float* right, int numSamples);
    int activeVoices() const noexcept;

private:
    struct Voice
    {
        bool active = false, released = false;
        int pitch = 0;
        uint64_t age = 0;
        std::vector<float> line;
        int length = 100, pos = 0;
        double frac = 0.0, apState = 0.0, apCoef = 0.0;
        double loopGain = 0.99, damp = 0.5, last = 0.0;
        double gain = 0.0, releaseMul = 1.0, releaseCoef = 1.0;
        double panL = 0.7, panR = 0.7;
        double silentFor = 0.0;
    };
    double sr = 44100.0;
    std::array<Voice, maxVoices> voices {};
    uint64_t counter = 0;
    uint32_t noise = 12345;
    double bodyA = 0.0, bodyB = 0.0, bodyA2 = 0.0, bodyB2 = 0.0; // two resonators (L/R share)
};

// The preview instrument for the current part.
class PreviewSynth
{
public:
    void prepare (double sampleRate);
    void setInstrument (Instrument i);
    Instrument getInstrument() const noexcept { return instrument; }
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);
    void controller (int number, int value);
    void allNotesOff (bool immediately);
    void render (float* left, float* right, int numSamples);
    int activeVoices() const noexcept;

private:
    Instrument instrument = Instrument::violin;
    BowedSynth violin, cello;
    PianoSynth piano;
    PluckSynth guitar;
};

} // namespace imp
