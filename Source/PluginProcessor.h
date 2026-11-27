#pragma once

#include "core/Improviser.h"
#include "core/PatternPlayer.h"
#include "core/PianoSynth.h"
#include "core/Synths.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <memory>

namespace ParamIDs
{
inline constexpr const char* instrument = "instrument";
inline constexpr const char* mode = "mode";
inline constexpr const char* key = "key";
inline constexpr const char* scale = "scale";
inline constexpr const char* density = "density";
inline constexpr const char* humanize = "humanize";
inline constexpr const char* swing = "swing";
inline constexpr const char* hearChords = "hearChords";
inline constexpr const char* volume = "volume";
inline constexpr const char* reverb = "reverb";
inline constexpr const char* midiOut = "midiOut";
} // namespace ParamIDs

enum class ExportWhat
{
    solo,
    chords,
    both // two tracks: solo and chords
};

// What the audio thread plays. Immutable once published.
struct PlaySnapshot
{
    std::vector<imp::Note> lead, backing;
    std::vector<imp::ControllerEvent> controllers;
    double loopBeats = 64.0;
    imp::Instrument instrument = imp::Instrument::violin;
    int version = 0;
};

// Workflow:
//   1. Type a chord progression (or pick a preset), or choose a scale.
//   2. Pick the instrument: violin, cello, piano or guitar.
//   3. A 16-bar improvisation is written in that instrument's style and
//      humanised (every note has its own velocity and timing).
//   4. Listen with the built-in sound, in sync with FL Studio or with Play,
//      then drag the MIDI into FL Studio. "New idea" writes another solo.
class PlayAlongProcessor : public juce::AudioProcessor,
                            public juce::ChangeBroadcaster,
                            private juce::AudioProcessorValueTreeState::Listener,
                            private juce::AsyncUpdater
{
public:
    PlayAlongProcessor();
    ~PlayAlongProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- Harmony (message thread) ---------------------------------------------
    bool isScaleMode() const;
    void setScaleMode (bool scale);
    const juce::String& getChordText() const noexcept { return chordText; }
    // Parses and uses the progression. Returns false (keeping the old one) if it doesn't parse.
    bool setChordText (const juce::String& text);
    const juce::String& getChordError() const noexcept { return chordError; }
    int getChordBars() const noexcept { return chordBars; }
    imp::Key currentKey() const; // the chosen scale, or the key detected from the chords
    juce::String harmonySummary() const;
    void applyPreset (int index);  // in the Key box's key
    void setKeyAndScale (int tonic, int scaleIndex);

    imp::Instrument getInstrument() const;
    void setInstrument (imp::Instrument i);

    // ---- Solo ----------------------------------------------------------------------
    const imp::Performance& getPerformance() const noexcept { return perf; }
    void newIdea();              // a new solo (new seed), remembered as a take
    void regenerate();           // the same take with the current settings
    bool canGoBack() const noexcept { return takeIndex > 0; }
    bool canGoForward() const noexcept { return takeIndex + 1 < (int) takes.size(); }
    void previousTake();
    void nextTake();
    int getTakeNumber() const noexcept { return takeIndex + 1; }
    int getTakeCount() const noexcept { return (int) takes.size(); }
    uint32_t getSeed() const noexcept { return takes.empty() ? 1u : takes[(size_t) takeIndex]; }

    // ---- Transport ----------------------------------------------------------------
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }
    double getHostBpm() const noexcept { return hostBpm.load(); }
    double getBeatsPerBar() const noexcept { return hostBeatsPerBar.load(); }
    void setPreviewPlaying (bool shouldPlay);
    bool isPreviewPlaying() const noexcept { return previewPlaying.load(); }
    double getPlayPositionBeats() const noexcept { return playPosition.load(); } // -1 when stopped
    void auditionNoteOn (int pitch, int velocity = 100);
    void auditionNoteOff (int pitch);

    // ---- MIDI files ------------------------------------------------------------------
    juce::MidiFile buildMidiFile (ExportWhat what) const;
    juce::File writeMidiToTempFile (ExportWhat what) const;
    bool saveMidi (const juce::File& f, ExportWhat what) const;
    juce::String exportName (ExportWhat what) const;
    // A file with chords becomes the progression; a melody sets the scale.
    bool importMidiFile (const juce::File& f, juce::String& message);
    bool importMidi (const juce::MidiFile& mf, juce::String& message);

    // ---- Editor settings (kept while loaded, and saved with the project) -----------
    struct UiState
    {
        int width = 1180, height = 740; // unscaled
        float scale = 1.0f;
    };
    UiState ui;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float) override;
    void handleAsyncUpdate() override;
    void rebuild();
    void publishSnapshot();
    int paramIndex (const char* id) const;
    float paramValue (const char* id) const;
    void setParam (const char* id, float plainValue);

    // Model
    juce::String chordText { "Am7 | D7 | Gmaj7 | Cmaj7 | F#m7b5 | B7 | Em | Em" }, chordError;
    std::vector<imp::ChordSpan> chords;
    int chordBars = 0;
    imp::Key detectedKey;
    std::vector<uint32_t> takes { 1 };
    int takeIndex = 0;
    imp::Performance perf;
    double perfBeatsPerBar = 4.0;
    bool restoring = false;

    // Audio
    juce::SpinLock snapLock;
    std::shared_ptr<const PlaySnapshot> snapshot;
    int snapshotVersion = 0, playedVersion = -1;
    imp::PatternPlayer leadPlayer, backingPlayer;
    imp::PreviewSynth lead;
    imp::PianoSynth backingPiano;
    juce::Reverb reverbFx;
    juce::MidiMessageCollector auditionQueue;
    std::vector<imp::PlayEvent> events;
    double currentSampleRate = 44100.0;
    double previewPpq = 0.0;
    juce::SmoothedValue<float> gainSmoothed;
    std::vector<float> rightScratch, backL, backR;

    std::atomic<bool> hostPlaying { false }, previewPlaying { false };
    std::atomic<double> hostBpm { 120.0 }, hostBeatsPerBar { 4.0 }, playPosition { -1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlayAlongProcessor)
};
