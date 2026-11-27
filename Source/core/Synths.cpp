#include "Synths.h"

#include <algorithm>
#include <cmath>

namespace imp
{
namespace
{
constexpr double twoPi = 6.283185307179586;
double mtof (double p) { return 440.0 * std::pow (2.0, (p - 69.0) / 12.0); }

float noise01 (uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (float) ((double) s / 4294967295.0 * 2.0 - 1.0);
}

double bump (double f, double centre, double widthOct)
{
    const double x = std::log2 (f / centre) / widthOct;
    return std::exp (-0.5 * x * x);
}
} // namespace

// ==== Bowed string ==========================================================================

void BowedSynth::prepare (double sampleRate, bool cello)
{
    sr = sampleRate;
    isCello = cello;
    tableLowPitch = cello ? 24 : 43;
    tables.clear();
    for (int p = tableLowPitch; p <= 112; p += 3)
    {
        std::vector<double> t ((size_t) tableSize, 0.0);
        const double f0 = mtof (p + 1.0);
        const double limit = std::min (sr * 0.45, 16000.0);
        for (int n = 1; n * f0 < limit && n <= 200; ++n)
        {
            const double f = n * f0;
            // Body: air and wood resonances plus the bridge "hill", rolled off on top.
            double body;
            if (cello)
                body = 0.45 + 1.1 * bump (f, 110.0, 0.35) + 0.9 * bump (f, 210.0, 0.4) + 0.6 * bump (f, 600.0, 0.5) + 0.5 * bump (f, 1600.0, 0.6);
            else
                body = 0.4 + 0.9 * bump (f, 280.0, 0.35) + 1.0 * bump (f, 460.0, 0.4) + 0.7 * bump (f, 1100.0, 0.5) + 1.0 * bump (f, 2900.0, 0.45);
            const double fc = cello ? 3200.0 : 5500.0;
            body /= 1.0 + (f / fc) * (f / fc);
            const double a = body / n;
            const double ph = (double) ((n * 7919) % 360) / 360.0 * twoPi; // fixed phases avoid a sharp sawtooth spike
            for (int i = 0; i < tableSize; ++i)
                t[(size_t) i] += a * std::sin (twoPi * n * i / tableSize + ph);
        }
        double peak = 1e-9;
        for (double x : t)
            peak = std::max (peak, std::abs (x));
        std::vector<float> tf ((size_t) tableSize + 1);
        for (int i = 0; i < tableSize; ++i)
            tf[(size_t) i] = (float) (t[(size_t) i] / peak);
        tf[(size_t) tableSize] = tf[0];
        tables.push_back (std::move (tf));
    }
    for (auto& v : voices)
        v = Voice();
}

void BowedSynth::noteOn (int pitch, int velocity)
{
    if (velocity <= 0)
    {
        noteOff (pitch);
        return;
    }
    Voice* v = nullptr;
    for (auto& x : voices)
        if (x.active && x.pitch == pitch)
            v = &x;
    if (v == nullptr)
        for (auto& x : voices)
            if (! x.active)
            {
                v = &x;
                break;
            }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices)
            if (x.age < v->age)
                v = &x;
    }
    const bool retrigger = v->active && v->pitch == pitch;
    const double vel = std::clamp (velocity / 127.0, 0.05, 1.0);
    v->active = true;
    v->released = false;
    v->pitch = pitch;
    v->age = ++counter;
    v->inc = mtof (pitch) / sr * tableSize;
    if (! retrigger)
    {
        v->env = 0.0;
        v->phase = 0.0;
        v->time = 0.0;
        v->vibPhase = (double) (counter % 7) / 7.0 * twoPi;
        v->lp = 0.0;
    }
    const double attack = (isCello ? 0.10 : 0.07) * (1.35 - 0.7 * vel);
    v->attackCoef = 1.0 - std::exp (-1.0 / (attack * sr));
    v->releaseCoef = 1.0 - std::exp (-1.0 / ((isCello ? 0.22 : 0.16) * sr));
    v->target = 1.0;
    v->gain = 0.22 * std::pow (vel, 1.3);
    const double cutoff = isCello ? 700.0 + 4200.0 * vel : 1400.0 + 7000.0 * vel;
    v->lpCoef = 1.0 - std::exp (-twoPi * std::min (cutoff, sr * 0.45) / sr);
    v->table = std::clamp ((pitch - tableLowPitch) / 3, 0, (int) tables.size() - 1);
    const double pan = std::clamp ((pitch - (isCello ? 52 : 76)) / 40.0, -0.4, 0.4);
    v->panL = std::cos ((pan + 1.0) * 0.25 * 3.14159265);
    v->panR = std::sin ((pan + 1.0) * 0.25 * 3.14159265);
    v->noise = (uint32_t) (pitch * 2654435761u) | 1u;
}

void BowedSynth::noteOff (int pitch)
{
    for (auto& v : voices)
        if (v.active && v.pitch == pitch && ! v.released)
        {
            v.released = true;
            v.target = 0.0;
        }
}

void BowedSynth::controller (int number, int value)
{
    const double x = std::clamp (value / 127.0, 0.0, 1.0);
    if (number == 11)
        expressionTarget = 0.25 + 0.75 * x;
    else if (number == 1)
        dynamicsTarget = 0.35 + 0.65 * x;
}

void BowedSynth::allNotesOff (bool immediately)
{
    for (auto& v : voices)
    {
        if (immediately)
            v.active = false;
        v.released = true;
        v.target = 0.0;
    }
}

int BowedSynth::activeVoices() const noexcept
{
    int n = 0;
    for (const auto& v : voices)
        n += v.active ? 1 : 0;
    return n;
}

void BowedSynth::render (float* left, float* right, int numSamples)
{
    if (tables.empty())
        return;
    const double smooth = 1.0 - std::exp (-1.0 / (0.03 * sr));
    const double vibRate = (isCello ? 5.0 : 5.7) * twoPi / sr;
    const double vibMax = isCello ? 0.0095 : 0.012;
    for (int i = 0; i < numSamples; ++i)
    {
        expression += (expressionTarget - expression) * smooth;
        dynamics += (dynamicsTarget - dynamics) * smooth;
        const double level = expression * dynamics;
        double l = 0.0, r = 0.0;
        for (auto& v : voices)
        {
            if (! v.active)
                continue;
            v.env += (v.target - v.env) * (v.released ? v.releaseCoef : v.attackCoef);
            if (v.released && v.env < 1e-4)
            {
                v.active = false;
                continue;
            }
            v.time += 1.0 / sr;
            const double vibAmt = vibMax * std::clamp ((v.time - 0.18) / 0.4, 0.0, 1.0);
            v.vibPhase += vibRate;
            if (v.vibPhase > twoPi)
                v.vibPhase -= twoPi;
            v.drift += (noise01 (v.noise) * 0.00002 - v.drift * 0.0005);
            v.phase += v.inc * (1.0 + vibAmt * std::sin (v.vibPhase) + v.drift);
            while (v.phase >= tableSize)
                v.phase -= tableSize;
            const auto& tab = tables[(size_t) v.table];
            const int k = (int) v.phase;
            const double fr = v.phase - k;
            double s = tab[(size_t) k] + (tab[(size_t) k + 1] - tab[(size_t) k]) * fr;
            s += noise01 (v.noise) * 0.05 * (0.4 + 0.6 * (1.0 - v.env)); // bow hair noise, more at the start
            v.lp += (s - v.lp) * v.lpCoef;
            const double out = v.lp * v.env * v.gain * level;
            l += out * v.panL;
            r += out * v.panR;
        }
        left[i] += (float) l;
        right[i] += (float) r;
    }
}

// ==== Plucked string =========================================================================

void PluckSynth::prepare (double sampleRate)
{
    sr = sampleRate;
    const int maxLen = (int) (sr / 30.0) + 8;
    for (auto& v : voices)
    {
        v = Voice();
        v.line.assign ((size_t) maxLen, 0.0f);
    }
    bodyA = bodyB = bodyA2 = bodyB2 = 0.0;
}

void PluckSynth::noteOn (int pitch, int velocity)
{
    if (velocity <= 0)
    {
        noteOff (pitch);
        return;
    }
    Voice* v = nullptr;
    for (auto& x : voices)
        if (x.active && x.pitch == pitch)
            v = &x; // same string: re-pluck
    if (v == nullptr)
        for (auto& x : voices)
            if (! x.active)
            {
                v = &x;
                break;
            }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices)
            if (x.age < v->age)
                v = &x;
    }
    const double vel = std::clamp (velocity / 127.0, 0.05, 1.0);
    const double f = mtof (pitch);
    double delay = sr / f - 0.5; // the loop filter adds half a sample
    int n = (int) std::floor (delay);
    double frac = delay - n;
    if (frac < 0.1)
    {
        --n;
        frac += 1.0;
    }
    n = std::clamp (n, 2, (int) v->line.size() - 1);
    v->active = true;
    v->released = false;
    v->pitch = pitch;
    v->age = ++counter;
    v->length = n;
    v->pos = 0;
    v->apCoef = (1.0 - frac) / (1.0 + frac);
    v->apState = 0.0;
    v->frac = 0.0;
    v->last = 0.0;
    const double t60 = std::clamp (4.2 - (pitch - 40) * 0.07, 0.7, 4.2);
    v->loopGain = std::pow (10.0, -3.0 / (t60 * f));
    v->damp = 0.5 - 0.17 * vel; // harder picking is brighter
    v->gain = 0.32 * std::pow (vel, 1.1);
    v->releaseMul = 1.0;
    v->releaseCoef = 1.0;
    v->silentFor = 0.0;
    const double pan = std::clamp ((pitch - 64) / 50.0, -0.3, 0.3);
    v->panL = std::cos ((pan + 1.0) * 0.25 * 3.14159265);
    v->panR = std::sin ((pan + 1.0) * 0.25 * 3.14159265);

    // Excitation: a filtered noise burst, with a comb for the pick position.
    const double brightness = 0.25 + 0.7 * vel;
    double lp = 0.0;
    std::vector<float> burst ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        lp += (noise01 (noise) - lp) * brightness;
        burst[(size_t) i] = (float) lp;
    }
    const int pick = std::max (1, (int) (n * 0.13));
    double mean = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const float x = burst[(size_t) i] - (i >= pick ? burst[(size_t) (i - pick)] : 0.0f);
        v->line[(size_t) i] = x;
        mean += x;
    }
    mean /= n;
    for (int i = 0; i < n; ++i)
        v->line[(size_t) i] -= (float) mean;
}

void PluckSynth::noteOff (int pitch)
{
    for (auto& v : voices)
        if (v.active && v.pitch == pitch && ! v.released)
        {
            v.released = true;
            v.releaseCoef = std::exp (-1.0 / (0.09 * sr)); // fingers damp the string
        }
}

void PluckSynth::allNotesOff (bool immediately)
{
    for (auto& v : voices)
    {
        if (immediately)
            v.active = false;
        v.released = true;
        v.releaseCoef = std::exp (-1.0 / (0.05 * sr));
    }
}

int PluckSynth::activeVoices() const noexcept
{
    int n = 0;
    for (const auto& v : voices)
        n += v.active ? 1 : 0;
    return n;
}

void PluckSynth::render (float* left, float* right, int numSamples)
{
    // Body resonators around 110 Hz and 230 Hz (40 Hz wide, peak gain 0.3 at any sample rate).
    auto coeffs = [this] (double f, double& c1, double& c2, double& g) {
        const double w = twoPi * f / sr;
        const double rr = std::exp (-3.14159265 * 40.0 / sr);
        c1 = 2.0 * rr * std::cos (w);
        c2 = -rr * rr;
        g = (1.0 - rr) * 2.0 * std::sin (w) * 0.3;
    };
    double a1, a2, ag, b1, b2, bg;
    coeffs (110.0, a1, a2, ag);
    coeffs (230.0, b1, b2, bg);
    for (int i = 0; i < numSamples; ++i)
    {
        double l = 0.0, r = 0.0, mono = 0.0;
        for (auto& v : voices)
        {
            if (! v.active)
                continue;
            const float cur = v.line[(size_t) v.pos];
            const double filtered = v.loopGain * ((1.0 - v.damp) * cur + v.damp * v.last);
            v.last = cur;
            // Fractional delay (all-pass) to tune the string exactly.
            const double ap = v.apCoef * filtered + v.apState;
            v.apState = filtered - v.apCoef * ap;
            v.line[(size_t) v.pos] = (float) ap;
            v.pos = (v.pos + 1) % v.length;
            if (v.released)
                v.releaseMul *= v.releaseCoef;
            const double out = cur * v.gain * v.releaseMul;
            l += out * v.panL;
            r += out * v.panR;
            mono += out;
            v.silentFor = std::abs (cur) < 1e-4 ? v.silentFor + 1.0 / sr : 0.0;
            if (v.releaseMul < 1e-3 || v.silentFor > 0.05)
                v.active = false;
        }
        const double ya = mono * ag + a1 * bodyA + a2 * bodyA2;
        bodyA2 = bodyA;
        bodyA = ya;
        const double yb = mono * bg + b1 * bodyB + b2 * bodyB2;
        bodyB2 = bodyB;
        bodyB = yb;
        const double body = (ya + yb);
        left[i] += (float) (l + body);
        right[i] += (float) (r + body);
    }
}

// ==== Preview instrument ======================================================================

void PreviewSynth::prepare (double sampleRate)
{
    violin.prepare (sampleRate, false);
    cello.prepare (sampleRate, true);
    piano.prepare (sampleRate);
    guitar.prepare (sampleRate);
}

void PreviewSynth::setInstrument (Instrument i)
{
    if (i == instrument)
        return;
    allNotesOff (false);
    instrument = i;
}

void PreviewSynth::noteOn (int pitch, int velocity)
{
    switch (instrument)
    {
        case Instrument::violin: violin.noteOn (pitch, velocity); break;
        case Instrument::cello: cello.noteOn (pitch, velocity); break;
        case Instrument::piano: piano.noteOn (pitch, velocity); break;
        case Instrument::guitar: guitar.noteOn (pitch, velocity); break;
    }
}

void PreviewSynth::noteOff (int pitch)
{
    violin.noteOff (pitch);
    cello.noteOff (pitch);
    piano.noteOff (pitch);
    guitar.noteOff (pitch);
}

void PreviewSynth::controller (int number, int value)
{
    if (number == 64)
        piano.setSustain (value >= 64);
    violin.controller (number, value);
    cello.controller (number, value);
}

void PreviewSynth::allNotesOff (bool immediately)
{
    violin.allNotesOff (immediately);
    cello.allNotesOff (immediately);
    piano.allNotesOff (immediately);
    piano.setSustain (false);
    guitar.allNotesOff (immediately);
}

void PreviewSynth::render (float* left, float* right, int numSamples)
{
    if (violin.activeVoices() > 0) violin.render (left, right, numSamples);
    if (cello.activeVoices() > 0) cello.render (left, right, numSamples);
    piano.render (left, right, numSamples);
    if (guitar.activeVoices() > 0) guitar.render (left, right, numSamples);
}

int PreviewSynth::activeVoices() const noexcept
{
    return violin.activeVoices() + cello.activeVoices() + piano.activeVoices() + guitar.activeVoices();
}

} // namespace imp
