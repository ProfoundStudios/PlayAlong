#pragma once

#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

// Shows the solo as a piano roll over 16 bars, with the chord names on top and
// each note's velocity underneath. Notes are shaded by velocity. Click a note
// to hear it.
class RollView : public juce::Component
{
public:
    explicit RollView (PlayAlongProcessor& p) : proc (p) {}
    void refresh();
    void setPlayhead (double beats);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int keyboardWidth = 40, labelHeight = 22, rulerHeight = 16, velocityHeight = 84;
    juce::Rectangle<int> gridArea() const;
    juce::Rectangle<int> velocityArea() const;
    float xForBeat (double beat) const;
    float yForPitch (int pitch) const; // top of the row
    int noteAt (juce::Point<float> p) const;
    static juce::Colour partColour (imp::Instrument inst, int part);

private:
    PlayAlongProcessor& proc;
    std::vector<imp::Note> notes;
    std::vector<imp::ChordSpan> chords;
    double length = 64.0, beatsPerBar = 4.0, playhead = -1.0;
    int lowPitch = 48, highPitch = 84;
    imp::Instrument instrument = imp::Instrument::violin;
    int auditionPitch = -1;
};

// A button-like area you drag out of the plugin to drop a MIDI file into FL Studio.
class FileDragSource : public juce::Component, public juce::SettableTooltipClient
{
public:
    FileDragSource (juce::String label, std::function<juce::File()> makeFile);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    std::function<juce::File()> makeFile;

private:
    juce::String label;
    bool dragging = false;
};

class PlayAlongEditor : public juce::AudioProcessorEditor,
                         public juce::DragAndDropContainer,
                         public juce::FileDragAndDropTarget,
                         private juce::ChangeListener,
                         private juce::Timer
{
public:
    explicit PlayAlongEditor (PlayAlongProcessor&);
    ~PlayAlongEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    // For tests
    RollView& getRoll() { return roll; }
    juce::TextEditor& getChordEditor() { return chordEditor; }
    juce::Button& getInstrumentButton (int i) { return instrumentButtons[(size_t) i]; }
    juce::Button& getModeButton (int i) { return i == 0 ? chordsModeButton : scaleModeButton; }
    juce::Button& getNewIdeaButton() { return generateButton; }
    juce::ComboBox& getPresetBox() { return presetBox; }
    void commitChordText();
    void showMessage (const juce::String& m);
    void setUiScale (float s) { applyScale (s); }
    float getUiScale() const noexcept { return uiScale; }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();
    void applyScale (float newScale);
    void showSaveMenu();

    PlayAlongProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    juce::TooltipWindow tooltips { this, 600 };

    struct Content : juce::Component
    {
        std::function<void (juce::Graphics&)> paintFn;
        void paint (juce::Graphics& g) override
        {
            if (paintFn)
                paintFn (g);
        }
    };
    Content content;
    float uiScale = 1.0f;
    juce::ComboBox sizeBox;
    juce::Label sizeLabel;

    // Top bar
    juce::Label title, status;
    juce::TextButton playButton { "Play" }, prevTake { "<" }, nextTake { ">" };
    juce::Label takeLabel;

    // 1. Harmony
    juce::Label harmonyHeading, chordHint, harmonyInfo, presetKeyLabel, keyLabel, scaleLabel;
    juce::TextButton chordsModeButton { "Chord progression" }, scaleModeButton { "Scale" };
    juce::TextEditor chordEditor;
    juce::ComboBox presetBox, presetKeyBox, keyBox, scaleBox;
    juce::TextButton loadMidiButton { "Load MIDI..." };

    // 2. Instrument
    juce::Label instrumentHeading, instrumentBlurb;
    std::array<juce::TextButton, imp::numInstruments> instrumentButtons;

    // 3. Feel
    juce::Label feelHeading, densityLabel, humanizeLabel, swingLabel;
    juce::ComboBox densityBox;
    juce::Slider humanizeSlider, swingSlider;
    juce::TextButton generateButton { "New idea" };

    // Roll
    RollView roll { proc };
    juce::Label rollHeading;

    // Bottom bar
    FileDragSource dragSolo, dragChords;
    juce::TextButton saveButton { "Save MIDI..." };
    juce::ToggleButton hearChordsToggle { "Hear chords" }, midiOutToggle { "MIDI out" };
    juce::Label volumeLabel, reverbLabel;
    juce::Slider volumeSlider, reverbSlider;

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<ComboAttachment> keyAtt, presetKeyAtt, scaleAtt, densityAtt;
    std::unique_ptr<SliderAttachment> humanizeAtt, swingAtt, volumeAtt, reverbAtt;
    std::unique_ptr<ButtonAttachment> hearAtt, midiOutAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    bool fileOver = false;
    juce::String message;
    juce::uint32 messageUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlayAlongEditor)
};
