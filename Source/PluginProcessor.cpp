#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::StringArray keyNames()
{
    juce::StringArray s;
    for (int i = 0; i < 12; ++i)
        s.add (imp::pitchClassName (i));
    return s;
}

juce::StringArray scaleChoices()
{
    juce::StringArray s;
    for (const auto& d : imp::scaleLibrary())
        s.add (d.name);
    return s;
}

juce::StringArray instrumentChoices()
{
    juce::StringArray s;
    for (int i = 0; i < imp::numInstruments; ++i)
        s.add (imp::instrumentName ((imp::Instrument) i));
    return s;
}

const char* const listenedIds[] { ParamIDs::instrument, ParamIDs::mode, ParamIDs::key, ParamIDs::scale, ParamIDs::density,
                                  ParamIDs::humanize, ParamIDs::swing, ParamIDs::hearChords };
} // namespace

PlayAlongProcessor::PlayAlongProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PlayAlong", createLayout())
{
    for (auto* id : listenedIds)
        apvts.addParameterListener (id, this);
    setChordText (chordText);
}

PlayAlongProcessor::~PlayAlongProcessor()
{
    cancelPendingUpdate();
    for (auto* id : listenedIds)
        apvts.removeParameterListener (id, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout PlayAlongProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::instrument, 1 }, "Instrument", instrumentChoices(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::mode, 1 }, "Improvise over", StringArray { "Chord progression", "Scale" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::key, 1 }, "Key", keyNames(), 9));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::scale, 1 }, "Scale", scaleChoices(),
                                                   juce::jmax (0, imp::findScale ("Natural Minor (Aeolian)"))));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::density, 1 }, "Density", StringArray { "Calm", "Flowing", "Busy" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::humanize, 1 }, "Humanize", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::swing, 1 }, "Swing", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::hearChords, 1 }, "Hear chords", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverb, 1 }, "Room", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.3f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::midiOut, 1 }, "MIDI out", false));
    return l;
}

int PlayAlongProcessor::paramIndex (const char* id) const { return (int) std::lround (apvts.getRawParameterValue (id)->load()); }
float PlayAlongProcessor::paramValue (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

void PlayAlongProcessor::setParam (const char* id, float plainValue)
{
    auto* p = apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

bool PlayAlongProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

// ---- Harmony -------------------------------------------------------------------------------

bool PlayAlongProcessor::isScaleMode() const { return paramIndex (ParamIDs::mode) == 1; }

void PlayAlongProcessor::setScaleMode (bool scale) { setParam (ParamIDs::mode, scale ? 1.0f : 0.0f); }

imp::Instrument PlayAlongProcessor::getInstrument() const
{
    return (imp::Instrument) juce::jlimit (0, imp::numInstruments - 1, paramIndex (ParamIDs::instrument));
}

void PlayAlongProcessor::setInstrument (imp::Instrument i) { setParam (ParamIDs::instrument, (float) (int) i); }

bool PlayAlongProcessor::setChordText (const juce::String& text)
{
    const auto parsed = imp::parseProgression (text.toStdString(), hostBeatsPerBar.load());
    if (! parsed.error.empty())
    {
        chordError = parsed.error;
        sendChangeMessage();
        return false;
    }
    chordError.clear();
    chordText = text.trim();
    chords = parsed.chords;
    chordBars = parsed.bars;
    detectedKey = imp::detectKeyForChords (chords);
    rebuild();
    return true;
}

imp::Key PlayAlongProcessor::currentKey() const
{
    if (isScaleMode() || chords.empty())
        return { juce::jlimit (0, 11, paramIndex (ParamIDs::key)), juce::jlimit (0, (int) imp::scaleLibrary().size() - 1, paramIndex (ParamIDs::scale)) };
    return detectedKey;
}

juce::String PlayAlongProcessor::harmonySummary() const
{
    if (isScaleMode() || chords.empty())
        return juce::String (currentKey().name()) + " scale";
    return juce::String (chordBars) + (chordBars == 1 ? " bar" : " bars") + " in " + juce::String (detectedKey.name())
         + (chordBars < 16 ? ", repeated to fill 16 bars" : chordBars > 16 ? " (the first 16 are used)" : "");
}

void PlayAlongProcessor::applyPreset (int index)
{
    const auto& presets = imp::progressionPresets();
    if (index < 0 || index >= (int) presets.size())
        return;
    const auto& pr = presets[(size_t) index];
    const int tonic = juce::jlimit (0, 11, paramIndex (ParamIDs::key));
    restoring = true;
    setParam (ParamIDs::mode, 0.0f);
    restoring = false;
    setChordText (imp::presetText (pr, tonic));
}

void PlayAlongProcessor::setKeyAndScale (int tonic, int scaleIndex)
{
    restoring = true;
    setParam (ParamIDs::key, (float) juce::jlimit (0, 11, tonic));
    setParam (ParamIDs::scale, (float) juce::jlimit (0, (int) imp::scaleLibrary().size() - 1, scaleIndex));
    restoring = false;
    rebuild();
}

// ---- Solo --------------------------------------------------------------------------------------

void PlayAlongProcessor::newIdea()
{
    // A fresh seed, kept in the take list (the newest 50).
    uint32_t seed = (uint32_t) juce::Random::getSystemRandom().nextInt (0x7ffffff0) + 2u;
    takes.resize ((size_t) takeIndex + 1);
    takes.push_back (seed);
    if (takes.size() > 50)
        takes.erase (takes.begin());
    takeIndex = (int) takes.size() - 1;
    rebuild();
}

void PlayAlongProcessor::regenerate() { rebuild(); }

void PlayAlongProcessor::previousTake()
{
    if (canGoBack())
    {
        --takeIndex;
        rebuild();
    }
}

void PlayAlongProcessor::nextTake()
{
    if (canGoForward())
    {
        ++takeIndex;
        rebuild();
    }
}

void PlayAlongProcessor::parameterChanged (const juce::String&, float)
{
    if (! restoring)
        triggerAsyncUpdate();
}

void PlayAlongProcessor::handleAsyncUpdate() { rebuild(); }

void PlayAlongProcessor::rebuild()
{
    imp::Harmony h;
    h.key = currentKey();
    h.scaleOnly = isScaleMode() || chords.empty();
    if (! h.scaleOnly)
    {
        // Re-time the progression if the host's time signature changed since it was parsed.
        if (std::abs (perfBeatsPerBar - hostBeatsPerBar.load()) > 1e-9 && chordError.isEmpty())
        {
            const auto parsed = imp::parseProgression (chordText.toStdString(), hostBeatsPerBar.load());
            if (parsed.error.empty())
                chords = parsed.chords;
        }
        h.chords = chords;
    }
    imp::ImproSettings s;
    s.instrument = getInstrument();
    s.density = juce::jlimit (0, 2, paramIndex (ParamIDs::density));
    s.humanize = paramValue (ParamIDs::humanize) / 100.0;
    s.swing = paramValue (ParamIDs::swing) / 100.0;
    s.seed = getSeed();
    s.bars = 16;
    s.beatsPerBar = hostBeatsPerBar.load();
    perfBeatsPerBar = s.beatsPerBar;
    perf = imp::improvise (h, s);
    publishSnapshot();
    sendChangeMessage();
}

void PlayAlongProcessor::publishSnapshot()
{
    auto s = std::make_shared<PlaySnapshot>();
    s->lead = perf.notes;
    s->controllers = perf.controllers;
    s->instrument = getInstrument();
    const bool hear = apvts.getRawParameterValue (ParamIDs::hearChords)->load() > 0.5f && s->instrument != imp::Instrument::piano;
    if (hear)
        s->backing = perf.backing;
    s->loopBeats = perf.lengthBeats;
    s->version = ++snapshotVersion;
    const juce::SpinLock::ScopedLockType sl (snapLock);
    snapshot = std::move (s);
}

// ---- Audio --------------------------------------------------------------------------------------

void PlayAlongProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto n = (size_t) juce::jmax (512, samplesPerBlock);
    rightScratch.assign (n, 0.0f);
    backL.assign (n, 0.0f);
    backR.assign (n, 0.0f);
    currentSampleRate = sampleRate;
    lead.prepare (sampleRate);
    backingPiano.prepare (sampleRate);
    leadPlayer.reset();
    backingPlayer.reset();
    auditionQueue.reset (sampleRate);
    reverbFx.setSampleRate (sampleRate);
    reverbFx.reset();
    gainSmoothed.reset (sampleRate, 0.05);
    gainSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (paramValue (ParamIDs::volume)));
}

void PlayAlongProcessor::setPreviewPlaying (bool shouldPlay)
{
    if (shouldPlay && ! previewPlaying.load())
        previewPpq = 0.0;
    previewPlaying = shouldPlay;
}

void PlayAlongProcessor::auditionNoteOn (int pitch, int velocity)
{
    auto m = juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, pitch), (juce::uint8) juce::jlimit (1, 127, velocity));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    auditionQueue.addMessageToQueue (m);
}

void PlayAlongProcessor::auditionNoteOff (int pitch)
{
    auto m = juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, pitch));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    auditionQueue.addMessageToQueue (m);
}

void PlayAlongProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    bool playing = false;
    double ppq = 0.0, bpm = 120.0, beatsPerBar = 4.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm(); b && *b > 1.0)
                bpm = *b;
            if (auto p = pos->getPpqPosition())
                ppq = *p;
            else if (auto t = pos->getTimeInSeconds())
                ppq = *t * bpm / 60.0;
            if (auto sig = pos->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                beatsPerBar = sig->numerator * 4.0 / sig->denominator;
        }
    hostPlaying = playing;
    hostBpm = bpm;
    if (std::abs (hostBeatsPerBar.load() - beatsPerBar) > 1e-9)
    {
        hostBeatsPerBar = beatsPerBar;
        triggerAsyncUpdate(); // rewrite the solo for the new time signature
    }

    const double beatsPerSample = bpm / 60.0 / currentSampleRate;
    bool run = playing;
    if (! playing && previewPlaying.load())
    {
        run = true;
        ppq = previewPpq;
    }
    previewPpq = run && ! playing ? ppq + numSamples * beatsPerSample : (playing ? 0.0 : previewPpq);
    const double blockEnd = ppq + numSamples * beatsPerSample;

    std::shared_ptr<const PlaySnapshot> snap;
    {
        const juce::SpinLock::ScopedTryLockType sl (snapLock);
        if (sl.isLocked())
            snap = snapshot;
    }
    static const PlaySnapshot empty;
    const auto& sn = snap != nullptr ? *snap : empty;
    if (snap != nullptr && snap->version != playedVersion)
    {
        if (playedVersion >= 0)
        {
            leadPlayer.invalidate();
            backingPlayer.invalidate();
        }
        playedVersion = snap->version;
    }
    lead.setInstrument (sn.instrument);

    const double loopBeats = sn.loopBeats;
    playPosition = run ? imp::PatternPlayer::wrap (ppq, loopBeats) : -1.0;

    auto toSample = [&] (double beatOffset) { return juce::jlimit (0, numSamples - 1, (int) std::floor (beatOffset / beatsPerSample)); };

    // Lead: the solo's notes and controllers.
    juce::MidiBuffer leadMidi;
    events.clear();
    leadPlayer.process (sn.lead, loopBeats, run, ppq, blockEnd, events);
    for (const auto& e : events)
        leadMidi.addEvent (e.velocity > 0 ? juce::MidiMessage::noteOn (1, e.pitch, (juce::uint8) e.velocity) : juce::MidiMessage::noteOff (1, e.pitch),
                           toSample (e.beatOffset));
    if (run && loopBeats > 0.0)
    {
        double a = ppq;
        while (a < blockEnd - 1e-12)
        {
            const double loopStart = std::floor (a / loopBeats) * loopBeats;
            const double segEnd = std::min (blockEnd, loopStart + loopBeats);
            const double pa = a - loopStart, pb = segEnd - loopStart;
            for (const auto& c : sn.controllers)
                if (c.beat >= pa - 1e-9 && c.beat < pb - 1e-9)
                    leadMidi.addEvent (juce::MidiMessage::controllerEvent (1, c.controller, juce::jlimit (0, 127, c.value)), toSample (c.beat - pa + (a - ppq)));
            a = segEnd;
        }
    }

    // Backing chords
    juce::MidiBuffer backMidi;
    events.clear();
    backingPlayer.process (sn.backing, loopBeats, run && ! sn.backing.empty(), ppq, blockEnd, events);
    for (const auto& e : events)
        backMidi.addEvent (e.velocity > 0 ? juce::MidiMessage::noteOn (2, e.pitch, (juce::uint8) e.velocity) : juce::MidiMessage::noteOff (2, e.pitch),
                           toSample (e.beatOffset));
    if (sn.backing.empty() && backingPiano.activeVoices() > 0 && ! run)
        backingPiano.allNotesOff (false);

    // What the lead instrument plays: host MIDI (play it from a keyboard), the solo, and auditioned notes.
    juce::MidiBuffer synthMidi;
    for (const auto meta : midi)
        synthMidi.addEvent (meta.getMessage(), meta.samplePosition);
    synthMidi.addEvents (leadMidi, 0, numSamples, 0);
    juce::MidiBuffer aud;
    auditionQueue.removeNextBlockOfMessages (aud, numSamples);
    synthMidi.addEvents (aud, 0, numSamples, 0);

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {
        if ((int) rightScratch.size() < numSamples)
            rightScratch.resize ((size_t) numSamples);
        std::fill (rightScratch.begin(), rightScratch.begin() + numSamples, 0.0f);
        R = rightScratch.data();
    }
    if ((int) backL.size() < numSamples)
    {
        backL.resize ((size_t) numSamples);
        backR.resize ((size_t) numSamples);
    }

    int cursor = 0;
    for (const auto meta : synthMidi)
    {
        const int pos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (pos > cursor)
        {
            lead.render (L + cursor, R + cursor, pos - cursor);
            cursor = pos;
        }
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            lead.noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())
            lead.noteOff (m.getNoteNumber());
        else if (m.isController())
            lead.controller (m.getControllerNumber(), m.getControllerValue());
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            lead.allNotesOff (m.isAllSoundOff());
    }
    if (cursor < numSamples)
        lead.render (L + cursor, R + cursor, numSamples - cursor);

    // Backing: a soft piano under the solo.
    std::fill (backL.begin(), backL.begin() + numSamples, 0.0f);
    std::fill (backR.begin(), backR.begin() + numSamples, 0.0f);
    cursor = 0;
    for (const auto meta : backMidi)
    {
        const int pos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (pos > cursor)
        {
            backingPiano.render (backL.data() + cursor, backR.data() + cursor, pos - cursor);
            cursor = pos;
        }
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            backingPiano.noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())
            backingPiano.noteOff (m.getNoteNumber());
    }
    if (cursor < numSamples)
        backingPiano.render (backL.data() + cursor, backR.data() + cursor, numSamples - cursor);
    for (int i = 0; i < numSamples; ++i)
    {
        L[i] += 0.45f * backL[(size_t) i];
        R[i] += 0.45f * backR[(size_t) i];
    }

    const float rv = paramValue (ParamIDs::reverb);
    if (rv > 0.001f)
    {
        juce::Reverb::Parameters p;
        p.roomSize = 0.55f + 0.35f * rv;
        p.damping = 0.4f;
        p.wetLevel = 0.34f * rv;
        p.dryLevel = 1.0f - 0.25f * rv;
        p.width = 0.9f;
        reverbFx.setParameters (p);
        reverbFx.processStereo (L, R, numSamples);
    }

    gainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (paramValue (ParamIDs::volume)));
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = gainSmoothed.getNextValue();
        L[i] = juce::jlimit (-1.5f, 1.5f, L[i] * g);
        R[i] = juce::jlimit (-1.5f, 1.5f, R[i] * g);
    }
    if (buffer.getNumChannels() == 1)
        for (int i = 0; i < numSamples; ++i)
            L[i] = 0.5f * (L[i] + R[i]);

    // MIDI out: the solo, so another instrument in the host can play it live.
    midi.clear();
    if (paramValue (ParamIDs::midiOut) > 0.5f)
        midi.addEvents (leadMidi, 0, numSamples, 0);
}

// ---- MIDI files ------------------------------------------------------------------------------

juce::String PlayAlongProcessor::exportName (ExportWhat what) const
{
    const juce::String inst = imp::instrumentName (getInstrument());
    const auto key = currentKey();
    juce::String n = "PlayAlong - " + inst + " - " + juce::String (key.name()) + " - take " + juce::String (getTakeNumber());
    if (what == ExportWhat::chords)
        n = "PlayAlong - chords - " + juce::String (key.name());
    else if (what == ExportWhat::both)
        n += " + chords";
    return juce::File::createLegalFileName (n);
}

juce::MidiFile PlayAlongProcessor::buildMidiFile (ExportWhat what) const
{
    static constexpr int tpq = 960;
    juce::MidiFile file;
    file.setTicksPerQuarterNote (tpq);
    const double bpm = hostBpm.load();
    const int num = juce::jlimit (1, 32, (int) std::lround (perfBeatsPerBar));

    auto makeTrack = [&] (const juce::String& name, const std::vector<imp::Note>& notes, const std::vector<imp::ControllerEvent>* ccs, int channel, bool withTempo) {
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0.0);
        if (withTempo)
        {
            seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0.0);
            seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (num, 4), 0.0);
        }
        if (ccs != nullptr)
            for (const auto& c : *ccs)
                seq.addEvent (juce::MidiMessage::controllerEvent (channel, c.controller, juce::jlimit (0, 127, c.value)), std::round (c.beat * tpq));
        for (const auto& n : notes)
        {
            const double a = std::round (n.start * tpq);
            const double b = std::max (a + 1.0, std::round (n.end() * tpq) - 1.0);
            seq.addEvent (juce::MidiMessage::noteOn (channel, n.pitch, (juce::uint8) juce::jlimit (1, 127, n.velocity)), a);
            seq.addEvent (juce::MidiMessage::noteOff (channel, n.pitch), b);
        }
        seq.sort();
        seq.updateMatchedPairs();
        return seq;
    };
    const juce::String soloName = juce::String (imp::instrumentName (getInstrument())) + " improvisation";
    if (what == ExportWhat::solo || what == ExportWhat::both)
        file.addTrack (makeTrack (soloName, perf.notes, &perf.controllers, 1, true));
    if (what == ExportWhat::chords || what == ExportWhat::both)
        file.addTrack (makeTrack ("Chords", perf.backing, nullptr, what == ExportWhat::both ? 2 : 1, what == ExportWhat::chords));
    return file;
}

bool PlayAlongProcessor::saveMidi (const juce::File& f, ExportWhat what) const
{
    f.deleteFile();
    juce::FileOutputStream out (f);
    return out.openedOk() && buildMidiFile (what).writeTo (out, what == ExportWhat::both ? 1 : 0);
}

juce::File PlayAlongProcessor::writeMidiToTempFile (ExportWhat what) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PlayAlong");
    dir.createDirectory();
    auto f = dir.getChildFile (exportName (what) + ".mid");
    return saveMidi (f, what) ? f : juce::File();
}

bool PlayAlongProcessor::importMidiFile (const juce::File& f, juce::String& message)
{
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        message = "Couldn't read " + f.getFileName() + " as a MIDI file.";
        return false;
    }
    return importMidi (mf, message);
}

bool PlayAlongProcessor::importMidi (const juce::MidiFile& mfIn, juce::String& message)
{
    juce::MidiFile mf (mfIn);
    const double tpq = mf.getTimeFormat() > 0 ? (double) mf.getTimeFormat() : 960.0;
    struct N
    {
        int pitch;
        double a, b;
    };
    std::vector<N> notes;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            const auto* e = seq.getEventPointer (i);
            if (! e->message.isNoteOn() || e->message.getChannel() == 10)
                continue;
            const double a = e->message.getTimeStamp() / tpq;
            const double b = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / tpq : a + 1.0;
            notes.push_back ({ e->message.getNoteNumber(), a, std::max (a + 0.0625, b) });
        }
    }
    if (notes.empty())
    {
        message = "The MIDI file has no notes.";
        return false;
    }
    std::sort (notes.begin(), notes.end(), [] (const N& x, const N& y) { return x.a < y.a || (x.a == y.a && x.pitch < y.pitch); });
    const double bpb = hostBeatsPerBar.load();
    const double offset = std::floor (notes.front().a / bpb + 1e-9) * bpb;
    for (auto& n : notes)
    {
        n.a -= offset;
        n.b -= offset;
    }

    // Group notes that start together into onsets.
    struct Onset
    {
        double a, b;
        std::vector<int> pitches;
    };
    std::vector<Onset> onsets;
    for (const auto& n : notes)
    {
        if (! onsets.empty() && n.a - onsets.back().a < 0.15)
        {
            onsets.back().pitches.push_back (n.pitch);
            onsets.back().b = std::max (onsets.back().b, n.b);
        }
        else
            onsets.push_back ({ n.a, n.b, { n.pitch } });
    }
    int chordOnsets = 0;
    for (const auto& o : onsets)
        chordOnsets += o.pitches.size() >= 3 ? 1 : 0;

    if (chordOnsets * 2 >= (int) onsets.size() || chordOnsets >= 4)
    {
        // Chords: name the chord at each half bar.
        auto chordAt = [&onsets] (double t) -> const Onset* {
            const Onset* best = nullptr;
            for (const auto& o : onsets)
                if (o.pitches.size() >= 2 && o.a <= t + 0.2)
                    best = &o;
            return best;
        };
        double endBeat = 0.0;
        for (const auto& n : notes)
            endBeat = std::max (endBeat, n.b);
        const int bars = juce::jlimit (1, 16, (int) std::ceil (endBeat / bpb - 0.1));
        juce::StringArray barTexts;
        for (int b = 0; b < bars; ++b)
        {
            juce::StringArray names;
            for (double half : { 0.0, 0.5 })
            {
                const auto* o = chordAt (b * bpb + half * bpb);
                if (o == nullptr)
                    continue;
                std::vector<int> p (o->pitches.begin(), o->pitches.end());
                const int lowest = *std::min_element (p.begin(), p.end());
                const juce::String name = imp::identifyChord (p, lowest);
                if (name.isNotEmpty() && (names.isEmpty() || names[names.size() - 1] != name))
                    names.add (name);
            }
            if (names.isEmpty())
                names.add (barTexts.isEmpty() ? juce::String ("C") : juce::String ("%"));
            barTexts.add (names.joinIntoString (" "));
        }
        const juce::String text = barTexts.joinIntoString (" | ");
        restoring = true;
        setParam (ParamIDs::mode, 0.0f);
        restoring = false;
        if (! setChordText (text))
        {
            message = "Couldn't read the chords in the file (" + chordError + ")";
            return false;
        }
        message = "Loaded " + juce::String (bars) + " bars of chords from the MIDI file.";
        return true;
    }

    // A melody: use the scale it fits best.
    std::vector<imp::Note> mel;
    for (const auto& n : notes)
        mel.push_back ({ n.pitch, n.a, n.b - n.a, 100 });
    const auto matches = imp::detectScales (mel, 5);
    if (matches.empty())
    {
        message = "Couldn't find a scale for the MIDI file.";
        return false;
    }
    restoring = true;
    setParam (ParamIDs::mode, 1.0f);
    restoring = false;
    setKeyAndScale (matches.front().key.tonic, matches.front().key.scale);
    message = "The melody fits " + juce::String (matches.front().key.name()) + ": improvising on that scale.";
    return true;
}

// ---- State ----------------------------------------------------------------------------------

void PlayAlongProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("Solo"), nullptr);
    juce::ValueTree solo ("Solo");
    solo.setProperty ("chords", chordText, nullptr);
    juce::StringArray seeds;
    for (auto s : takes)
        seeds.add (juce::String ((juce::int64) s));
    solo.setProperty ("takes", seeds.joinIntoString (","), nullptr);
    solo.setProperty ("take", takeIndex, nullptr);
    state.appendChild (solo, nullptr);
    state.removeChild (state.getChildWithName ("UI"), nullptr);
    juce::ValueTree uiTree ("UI");
    uiTree.setProperty ("width", ui.width, nullptr);
    uiTree.setProperty ("height", ui.height, nullptr);
    uiTree.setProperty ("scale", ui.scale, nullptr);
    state.appendChild (uiTree, nullptr);
    juce::MemoryOutputStream out (destData, false);
    state.writeToStream (out);
}

void PlayAlongProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.isValid() || ! state.hasType (apvts.state.getType()))
        return;
    auto solo = state.getChildWithName ("Solo");
    state.removeChild (solo, nullptr);
    if (auto uiTree = state.getChildWithName ("UI"); uiTree.isValid())
    {
        ui.width = juce::jlimit (600, 4000, (int) uiTree.getProperty ("width", ui.width));
        ui.height = juce::jlimit (400, 3000, (int) uiTree.getProperty ("height", ui.height));
        ui.scale = juce::jlimit (0.5f, 2.5f, (float) uiTree.getProperty ("scale", ui.scale));
        state.removeChild (uiTree, nullptr);
    }
    restoring = true;
    apvts.replaceState (state);
    restoring = false;
    cancelPendingUpdate();
    if (solo.isValid())
    {
        takes.clear();
        for (const auto& t : juce::StringArray::fromTokens (solo.getProperty ("takes").toString(), ",", ""))
            if (t.trim().isNotEmpty())
                takes.push_back ((uint32_t) t.getLargeIntValue());
        if (takes.empty())
            takes.push_back (1);
        takeIndex = juce::jlimit (0, (int) takes.size() - 1, (int) solo.getProperty ("take", 0));
        const juce::String text = solo.getProperty ("chords").toString();
        if (text.isNotEmpty() && setChordText (text))
            return; // rebuilt
    }
    rebuild();
}

juce::AudioProcessorEditor* PlayAlongProcessor::createEditor()
{
    return new PlayAlongEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PlayAlongProcessor();
}
