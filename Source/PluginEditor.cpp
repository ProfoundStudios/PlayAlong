#include "PluginEditor.h"

namespace
{
const juce::Colour bg (0xff15171c), panel (0xff1d2027), gridBg (0xff1a1d23), rowDark (0xff16181d), lineFaint (0xff262a32),
    lineBeat (0xff323743), lineBar (0xff4a5162), textDim (0xff8a93a6), accent (0xff7c83ff);
constexpr int baseW = 1180, baseH = 740, minW = 1060, minH = 680;

bool isBlackKey (int pitch)
{
    const int pc = imp::pitchClass (pitch);
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}
} // namespace

// ==== RollView ==============================================================================

juce::Colour RollView::partColour (imp::Instrument inst, int part)
{
    if (part == 1)
        return juce::Colour (0xff7c83ff); // piano left hand
    juce::Colour c;
    switch (inst)
    {
        case imp::Instrument::violin: c = juce::Colour (0xffff9f43); break;
        case imp::Instrument::cello: c = juce::Colour (0xffe8655a); break;
        case imp::Instrument::piano: c = juce::Colour (0xff4fc3f7); break;
        case imp::Instrument::guitar: c = juce::Colour (0xff8be28b); break;
    }
    return part == 2 ? c.withRotatedHue (0.08f).brighter (0.3f) : c;
}

void RollView::refresh()
{
    const auto& perf = proc.getPerformance();
    notes = perf.notes;
    chords = perf.chords;
    length = perf.lengthBeats;
    beatsPerBar = proc.getBeatsPerBar();
    instrument = proc.getInstrument();
    int lo = 127, hi = 0;
    for (const auto& n : notes)
    {
        lo = std::min (lo, n.pitch);
        hi = std::max (hi, n.pitch);
    }
    if (notes.empty())
        lo = 48, hi = 84;
    lo -= 2;
    hi += 2;
    while (hi - lo < 30)
    {
        --lo;
        ++hi;
    }
    lowPitch = juce::jlimit (0, 127, lo);
    highPitch = juce::jlimit (0, 127, hi);
    repaint();
}

void RollView::setPlayhead (double beats)
{
    if (std::abs (beats - playhead) > 1e-6)
    {
        playhead = beats;
        repaint();
    }
}

juce::Rectangle<int> RollView::gridArea() const
{
    auto r = getLocalBounds();
    r.removeFromTop (labelHeight + rulerHeight);
    r.removeFromBottom (velocityHeight + 6);
    r.removeFromLeft (keyboardWidth);
    return r;
}

juce::Rectangle<int> RollView::velocityArea() const
{
    auto r = getLocalBounds();
    r = r.removeFromBottom (velocityHeight);
    r.removeFromLeft (keyboardWidth);
    return r;
}

float RollView::xForBeat (double beat) const
{
    const auto g = gridArea();
    return (float) g.getX() + (float) (beat / std::max (1.0, length)) * (float) g.getWidth();
}

float RollView::yForPitch (int pitch) const
{
    const auto g = gridArea();
    const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
    return (float) g.getY() + (float) (highPitch - pitch) * rowH;
}

int RollView::noteAt (juce::Point<float> p) const
{
    const auto g = gridArea();
    const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
    for (int i = (int) notes.size(); --i >= 0;)
    {
        const auto& n = notes[(size_t) i];
        juce::Rectangle<float> r (xForBeat (n.start), yForPitch (n.pitch), std::max (3.0f, xForBeat (n.end()) - xForBeat (n.start)), rowH);
        if (r.expanded (1.0f).contains (p))
            return i;
    }
    return -1;
}

void RollView::mouseDown (const juce::MouseEvent& e)
{
    const int i = noteAt (e.position);
    if (i >= 0)
    {
        auditionPitch = notes[(size_t) i].pitch;
        proc.auditionNoteOn (auditionPitch, notes[(size_t) i].velocity);
    }
    else if (e.x < keyboardWidth && gridArea().contains (keyboardWidth + 1, e.y))
    {
        const auto g = gridArea();
        const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
        auditionPitch = highPitch - (int) ((e.position.y - (float) g.getY()) / rowH);
        proc.auditionNoteOn (auditionPitch, 90);
    }
}

void RollView::mouseUp (const juce::MouseEvent&)
{
    if (auditionPitch >= 0)
        proc.auditionNoteOff (auditionPitch);
    auditionPitch = -1;
}

void RollView::paint (juce::Graphics& g)
{
    const auto grid = gridArea();
    const auto vel = velocityArea();
    const float rowH = (float) grid.getHeight() / (float) (highPitch - lowPitch + 1);
    g.fillAll (gridBg);

    // Rows and keyboard
    for (int p = lowPitch; p <= highPitch; ++p)
    {
        const float y = yForPitch (p);
        g.setColour (isBlackKey (p) ? rowDark : gridBg);
        g.fillRect ((float) grid.getX(), y, (float) grid.getWidth(), rowH);
        g.setColour (isBlackKey (p) ? juce::Colour (0xff2a2d34) : juce::Colour (0xffd9dce3));
        g.fillRect (0.0f, y, (float) keyboardWidth - 1.0f, rowH - 0.5f);
        if (imp::pitchClass (p) == 0 && rowH >= 6.0f)
        {
            g.setColour (juce::Colour (0xff6b7282));
            g.setFont (juce::FontOptions (juce::jmin (11.0f, rowH + 2.0f)));
            g.drawText (imp::midiNoteName (p), 2, (int) y, keyboardWidth - 4, (int) std::ceil (rowH), juce::Justification::centredRight);
        }
    }

    // Beat and bar lines (over the roll and the velocity lane)
    const int bars = (int) std::ceil (length / beatsPerBar - 1e-9);
    for (double b = 0.0; b <= length + 1e-9; b += 1.0)
    {
        const bool bar = std::fmod (b, beatsPerBar) < 1e-9;
        const bool phrase = bar && std::fmod (b, beatsPerBar * 4.0) < 1e-9;
        const float x = xForBeat (b);
        g.setColour (phrase ? lineBar.brighter (0.3f) : bar ? lineBar : lineFaint);
        g.drawVerticalLine ((int) x, (float) grid.getY(), (float) grid.getBottom());
        g.drawVerticalLine ((int) x, (float) vel.getY(), (float) vel.getBottom());
    }
    // Ruler: bar numbers
    g.setFont (juce::FontOptions (10.5f));
    for (int b = 0; b < bars; ++b)
    {
        const float x = xForBeat (b * beatsPerBar);
        g.setColour (b % 4 == 0 ? juce::Colours::white.withAlpha (0.8f) : textDim);
        g.drawText (juce::String (b + 1), (int) x + 3, labelHeight, 30, rulerHeight, juce::Justification::centredLeft);
    }

    // Chord names
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    for (size_t i = 0; i < chords.size(); ++i)
    {
        const auto& c = chords[i];
        const float x0 = xForBeat (c.start), x1 = xForBeat (c.end());
        juce::Rectangle<float> r (x0 + 1.0f, 2.0f, x1 - x0 - 2.0f, (float) labelHeight - 4.0f);
        g.setColour (i % 2 == 0 ? panel.brighter (0.1f) : panel.brighter (0.05f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        if (r.getWidth() > 14.0f)
            g.drawFittedText (c.symbol.text, r.toNearestInt().reduced (3, 0), juce::Justification::centredLeft, 1, 0.7f);
    }

    // Notes, shaded by velocity
    for (const auto& n : notes)
    {
        const float x0 = xForBeat (n.start), x1 = xForBeat (n.end());
        juce::Rectangle<float> r (x0, yForPitch (n.pitch) + 0.5f, std::max (2.5f, x1 - x0 - 0.5f), std::max (2.0f, rowH - 1.0f));
        const auto base = partColour (instrument, n.part);
        const float v = (float) n.velocity / 127.0f;
        g.setColour (base.withMultipliedBrightness (0.35f + 0.75f * v).withAlpha (n.part == 2 ? 0.85f : 1.0f));
        g.fillRoundedRectangle (r, std::min (2.5f, rowH * 0.3f));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (r, std::min (2.5f, rowH * 0.3f), 0.6f);
    }

    // Velocity lane
    g.setColour (panel);
    g.fillRect (0, vel.getY(), keyboardWidth, vel.getHeight());
    g.setColour (textDim);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawFittedText ("VEL", 0, vel.getY() + 4, keyboardWidth - 4, 14, juce::Justification::centredRight, 1);
    g.setColour (lineBeat);
    for (int level : { 32, 64, 96 })
    {
        const float y = (float) vel.getBottom() - (float) level / 127.0f * (float) (vel.getHeight() - 4);
        g.drawHorizontalLine ((int) y, (float) vel.getX(), (float) vel.getRight());
    }
    for (const auto& n : notes)
    {
        const float x = xForBeat (n.start);
        const float h = (float) n.velocity / 127.0f * (float) (vel.getHeight() - 4);
        const auto c = partColour (instrument, n.part);
        g.setColour (c.withAlpha (0.85f));
        g.fillRect (x, (float) vel.getBottom() - h, 1.6f, h);
        g.fillEllipse (x - 1.6f, (float) vel.getBottom() - h - 1.6f, 4.0f, 4.0f);
    }
    g.setColour (lineBeat);
    g.drawRect (vel);

    // Playhead
    if (playhead >= 0.0)
    {
        const float x = xForBeat (playhead);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawVerticalLine ((int) x, (float) labelHeight, (float) getHeight());
    }
    g.setColour (lineBeat);
    g.drawRect (grid);
}

// ==== File drag source ===============================================================================

FileDragSource::FileDragSource (juce::String l, std::function<juce::File()> f) : makeFile (std::move (f)), label (std::move (l))
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void FileDragSource::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (accent.withAlpha (isMouseOver() ? 0.35f : 0.22f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (accent);
    const float dashes[] { 4.0f, 3.0f };
    juce::Path outline;
    outline.addRoundedRectangle (r, 5.0f);
    juce::Path dashed;
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
    g.fillPath (dashed);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::String::fromUTF8 ("\xe2\x87\xb2 ") + label, getLocalBounds(), juce::Justification::centred);
}

void FileDragSource::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5)
        return;
    const auto f = makeFile();
    if (! f.existsAsFile())
        return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
}

// ==== Editor ===========================================================================================

PlayAlongEditor::PlayAlongEditor (PlayAlongProcessor& p)
    : AudioProcessorEditor (p),
      proc (p),
      dragSolo ("Drag solo", [&p] { return p.writeMidiToTempFile (ExportWhat::solo); }),
      dragChords ("Drag chords", [&p] { return p.writeMidiToTempFile (ExportWhat::chords); })
{
    lnf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    lnf.setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    lnf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2f3a));
    lnf.setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.75f));
    lnf.setColour (juce::Slider::thumbColourId, accent);
    lnf.setColour (juce::Slider::trackColourId, accent.withAlpha (0.6f));
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    lnf.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111318));
    lnf.setColour (juce::TextEditor::outlineColourId, lineBar);
    lnf.setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setLookAndFeel (&lnf);

    auto setupLabel = [this] (juce::Label& l, const juce::String& text, float size = 13.0f, bool bold = false) {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, bold ? juce::Colours::white : textDim);
        content.addAndMakeVisible (l);
    };
    setupLabel (title, "PlayAlong", 20.0f, true);
    setupLabel (status, "");
    status.setJustificationType (juce::Justification::centredRight);
    setupLabel (takeLabel, "Take 1");
    takeLabel.setJustificationType (juce::Justification::centred);
    setupLabel (harmonyHeading, "1   IMPROVISE OVER", 12.0f, true);
    setupLabel (instrumentHeading, "2   INSTRUMENT", 12.0f, true);
    setupLabel (feelHeading, "3   FEEL", 12.0f, true);
    setupLabel (rollHeading, "16-BAR IMPROVISATION", 11.0f, true);
    rollHeading.setColour (juce::Label::textColourId, textDim);
    setupLabel (chordHint, "One chord per bar, or bars with |  e.g.  Dm7 G7 | Cmaj7 | %   (- holds a beat, Am:2 holds 2 bars)", 11.5f);
    chordHint.setMinimumHorizontalScale (1.0f);
    setupLabel (harmonyInfo, "", 12.5f);
    harmonyInfo.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
    setupLabel (presetKeyLabel, "in");
    setupLabel (keyLabel, "Key");
    setupLabel (scaleLabel, "Scale");
    setupLabel (instrumentBlurb, "", 12.0f);
    instrumentBlurb.setJustificationType (juce::Justification::topLeft);
    setupLabel (densityLabel, "Density");
    setupLabel (humanizeLabel, "Humanize");
    setupLabel (swingLabel, "Swing");
    setupLabel (volumeLabel, "Volume");
    setupLabel (reverbLabel, "Room");

    // Top bar
    playButton.setClickingTogglesState (false);
    playButton.onClick = [this] { proc.setPreviewPlaying (! proc.isPreviewPlaying()); };
    playButton.setTooltip ("Play the solo with the built-in sound (space bar). When FL Studio plays, it follows the song instead.");
    prevTake.onClick = [this] { proc.previousTake(); };
    nextTake.onClick = [this] { proc.nextTake(); };
    prevTake.setTooltip ("The previous take");
    nextTake.setTooltip ("The next take");
    for (auto* b : { &playButton, &prevTake, &nextTake })
        content.addAndMakeVisible (b);
    sizeLabel.setText ("Size", juce::dontSendNotification);
    sizeLabel.setColour (juce::Label::textColourId, textDim);
    content.addAndMakeVisible (sizeLabel);
    for (int pct : { 75, 90, 100, 110, 125, 150, 175, 200 })
        sizeBox.addItem (juce::String (pct) + "%", pct);
    sizeBox.onChange = [this] { applyScale ((float) sizeBox.getSelectedId() / 100.0f); };
    sizeBox.setTooltip ("Overall plugin size. Remembered when you close and reopen the plugin, and saved with the project.");
    content.addAndMakeVisible (sizeBox);

    // 1. Harmony
    for (auto* b : { &chordsModeButton, &scaleModeButton })
    {
        b->setClickingTogglesState (false);
        b->setRadioGroupId (1);
        content.addAndMakeVisible (b);
    }
    chordsModeButton.onClick = [this] { proc.setScaleMode (false); };
    scaleModeButton.onClick = [this] { proc.setScaleMode (true); };
    chordsModeButton.setTooltip ("Improvise over a chord progression you type (or a preset)");
    scaleModeButton.setTooltip ("Improvise on a scale, with no chord changes");
    chordEditor.setMultiLine (true, true);
    chordEditor.setReturnKeyStartsNewLine (false);
    chordEditor.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    chordEditor.setText (proc.getChordText(), false);
    chordEditor.onReturnKey = [this] { commitChordText(); };
    chordEditor.onFocusLost = [this] { commitChordText(); };
    chordEditor.setTooltip ("Type the chords and press Enter. Am7, F#m7b5, Bb7(#9), C/E, Gsus4, Dmaj9 ... all work.");
    chordEditor.setTextToShowWhenEmpty ("Am7 | D7 | Gmaj7 | Cmaj7", textDim);
    content.addAndMakeVisible (chordEditor);
    presetBox.setTextWhenNothingSelected ("Presets...");
    int id = 1;
    juce::String lastGroup;
    for (const auto& pr : imp::progressionPresets())
    {
        const juce::String group = pr.minor ? "Minor" : "Major";
        if (group != lastGroup)
        {
            presetBox.addSectionHeading (group);
            lastGroup = group;
        }
        presetBox.addItem (pr.name, id++);
    }
    presetBox.onChange = [this] {
        const int sel = presetBox.getSelectedId();
        if (sel > 0)
        {
            proc.applyPreset (sel - 1);
            chordEditor.setText (proc.getChordText(), false);
            presetBox.setSelectedId (0, juce::dontSendNotification);
        }
    };
    presetBox.setTooltip ("Common progressions, written in the key on the right");
    content.addAndMakeVisible (presetBox);
    for (auto* kb : { &presetKeyBox, &keyBox })
    {
        for (int i = 0; i < 12; ++i)
            kb->addItem (imp::pitchClassName (i), i + 1);
        content.addAndMakeVisible (kb);
    }
    presetKeyBox.setTooltip ("The key presets are written in");
    {
        int sid = 1;
        juce::String fam;
        for (const auto& d : imp::scaleLibrary())
        {
            if (d.family != fam.toStdString())
            {
                scaleBox.addSectionHeading (d.family);
                fam = d.family;
            }
            scaleBox.addItem (d.name, sid++);
        }
    }
    content.addAndMakeVisible (scaleBox);
    loadMidiButton.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Load chords or a melody from a MIDI file", juce::File(), "*.mid;*.midi");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (f.existsAsFile())
                filesDropped ({ f.getFullPathName() }, 0, 0);
        });
    };
    loadMidiButton.setTooltip ("Use the chords from a MIDI file (or the scale of a melody). You can also drop a .mid file anywhere on the plugin.");
    content.addAndMakeVisible (loadMidiButton);

    // 2. Instrument
    for (int i = 0; i < imp::numInstruments; ++i)
    {
        auto& b = instrumentButtons[(size_t) i];
        b.setButtonText (imp::instrumentName ((imp::Instrument) i));
        b.setRadioGroupId (2);
        b.setColour (juce::TextButton::buttonOnColourId, RollView::partColour ((imp::Instrument) i, 0).withAlpha (0.6f));
        b.onClick = [this, i] { proc.setInstrument ((imp::Instrument) i); };
        content.addAndMakeVisible (b);
    }

    // 3. Feel
    densityBox.addItemList ({ "Calm", "Flowing", "Busy" }, 1);
    densityBox.setTooltip ("How many notes: calm (long notes, space), flowing, or busy (runs and fast licks)");
    content.addAndMakeVisible (densityBox);
    for (auto* s : { &humanizeSlider, &swingSlider, &volumeSlider, &reverbSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        content.addAndMakeVisible (s);
    }
    humanizeSlider.setTooltip ("How much timing, length and velocity vary like a real player. At 0 the notes sit on the grid, but dynamics still follow the phrases.");
    swingSlider.setTooltip ("Swing the off-beat 8ths (100% = triplet swing)");
    generateButton.setButtonText ("New idea");
    generateButton.setColour (juce::TextButton::buttonColourId, accent.withAlpha (0.8f));
    generateButton.onClick = [this] {
        commitChordText();
        proc.newIdea();
    };
    generateButton.setTooltip ("Write a new improvisation with the same settings. Use < and > at the top to go back to earlier takes.");
    content.addAndMakeVisible (generateButton);

    content.addAndMakeVisible (roll);

    // Bottom bar
    dragSolo.setTooltip ("Drag the solo into FL Studio's piano roll or playlist, then load your violin, cello, piano or guitar on that channel");
    dragChords.setTooltip ("Drag the chords (as a simple pad) into FL Studio");
    content.addAndMakeVisible (dragSolo);
    content.addAndMakeVisible (dragChords);
    saveButton.onClick = [this] { showSaveMenu(); };
    content.addAndMakeVisible (saveButton);
    hearChordsToggle.setTooltip ("Play the chords softly under the solo (preview only)");
    midiOutToggle.setTooltip ("Also send the solo out of the plugin as MIDI, so another channel can play it live");
    content.addAndMakeVisible (hearChordsToggle);
    content.addAndMakeVisible (midiOutToggle);

    keyAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::key, keyBox);
    presetKeyAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::key, presetKeyBox);
    scaleAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::scale, scaleBox);
    densityAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::density, densityBox);
    humanizeAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::humanize, humanizeSlider);
    swingAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::swing, swingSlider);
    volumeAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::volume, volumeSlider);
    reverbAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::reverb, reverbSlider);
    hearAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearChords, hearChordsToggle);
    midiOutAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::midiOut, midiOutToggle);
    humanizeSlider.setTextValueSuffix ("%");
    swingSlider.setTextValueSuffix ("%");
    volumeSlider.setTextValueSuffix (" dB");

    content.paintFn = [this] (juce::Graphics& g) {
        g.fillAll (bg);
        g.setColour (panel);
        g.fillRect (0, 0, content.getWidth(), 48);
        g.fillRect (0, content.getHeight() - 60, content.getWidth(), 60);
        g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 58.0f, 366.0f, (float) content.getHeight() - 128.0f), 6.0f);
    };
    addAndMakeVisible (content);

    setWantsKeyboardFocus (true);
    proc.addChangeListener (this);
    setResizable (true, true);
    const auto saved = proc.ui;
    uiScale = juce::jlimit (0.5f, 2.5f, saved.scale);
    sizeBox.setSelectedId (juce::roundToInt (uiScale * 100.0f), juce::dontSendNotification);
    setResizeLimits ((int) (minW * uiScale), (int) (minH * uiScale), (int) (2600 * uiScale), (int) (1700 * uiScale));
    setSize (juce::roundToInt ((float) juce::jmax (minW, saved.width) * uiScale), juce::roundToInt ((float) juce::jmax (minH, saved.height) * uiScale));
    refreshAll();
    startTimerHz (30);
}

PlayAlongEditor::~PlayAlongEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void PlayAlongEditor::commitChordText()
{
    const auto text = chordEditor.getText();
    if (text.trim() == proc.getChordText() && proc.getChordError().isEmpty())
        return;
    if (proc.setChordText (text) && proc.isScaleMode())
        proc.setScaleMode (false);
    refreshAll();
}

void PlayAlongEditor::showMessage (const juce::String& m)
{
    message = m;
    messageUntil = juce::Time::getMillisecondCounter() + 6000;
}

void PlayAlongEditor::showSaveMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Solo");
    m.addItem (2, "Solo + chords (two tracks)");
    m.addItem (3, "Chords only");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (saveButton), [this] (int r) {
        if (r <= 0)
            return;
        const auto what = r == 1 ? ExportWhat::solo : r == 2 ? ExportWhat::both : ExportWhat::chords;
        chooser = std::make_unique<juce::FileChooser> ("Save MIDI", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (proc.exportName (what) + ".mid"), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, what] (const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f == juce::File())
                return;
            if (! f.hasFileExtension ("mid"))
                f = f.withFileExtension ("mid");
            showMessage (proc.saveMidi (f, what) ? "Saved " + f.getFileName() : "Couldn't save " + f.getFileName());
        });
    });
}

void PlayAlongEditor::paint (juce::Graphics& g) { g.fillAll (bg); }

void PlayAlongEditor::paintOverChildren (juce::Graphics& g)
{
    if (fileOver)
    {
        g.setColour (accent.withAlpha (0.18f));
        g.fillRect (getLocalBounds());
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("Drop MIDI: chords become the progression, a melody sets the scale", getLocalBounds(), juce::Justification::centred);
    }
}

void PlayAlongEditor::applyScale (float newScale)
{
    newScale = juce::jlimit (0.5f, 2.5f, newScale);
    if (std::abs (newScale - uiScale) < 1e-4f)
        return;
    const int w = juce::roundToInt ((float) getWidth() / uiScale), h = juce::roundToInt ((float) getHeight() / uiScale);
    uiScale = newScale;
    proc.ui.scale = newScale;
    sizeBox.setSelectedId (juce::roundToInt (newScale * 100.0f), juce::dontSendNotification);
    setResizeLimits ((int) (minW * uiScale), (int) (minH * uiScale), (int) (2600 * uiScale), (int) (1700 * uiScale));
    setSize (juce::roundToInt ((float) w * uiScale), juce::roundToInt ((float) h * uiScale));
    resized();
}

void PlayAlongEditor::resized()
{
    const int w = juce::jmax (minW, juce::roundToInt ((float) getWidth() / uiScale));
    const int h = juce::jmax (minH, juce::roundToInt ((float) getHeight() / uiScale));
    content.setTransform (juce::AffineTransform::scale (uiScale));
    content.setBounds (0, 0, w, h);
    proc.ui.width = w;
    proc.ui.height = h;

    auto r = content.getLocalBounds();
    auto top = r.removeFromTop (48).reduced (12, 9);
    title.setBounds (top.removeFromLeft (150));
    playButton.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (16);
    prevTake.setBounds (top.removeFromLeft (30));
    takeLabel.setBounds (top.removeFromLeft (84));
    nextTake.setBounds (top.removeFromLeft (30));
    sizeBox.setBounds (top.removeFromRight (84));
    sizeLabel.setBounds (top.removeFromRight (36));
    top.removeFromRight (12);
    status.setBounds (top);

    auto bottom = r.removeFromBottom (60).reduced (12, 12);
    dragSolo.setBounds (bottom.removeFromLeft (150));
    bottom.removeFromLeft (8);
    dragChords.setBounds (bottom.removeFromLeft (140));
    bottom.removeFromLeft (8);
    saveButton.setBounds (bottom.removeFromLeft (110));
    bottom.removeFromLeft (18);
    hearChordsToggle.setBounds (bottom.removeFromLeft (112));
    midiOutToggle.setBounds (bottom.removeFromLeft (92));
    reverbSlider.setBounds (bottom.removeFromRight (150));
    reverbLabel.setBounds (bottom.removeFromRight (44));
    bottom.removeFromRight (10);
    volumeSlider.setBounds (bottom.removeFromRight (170));
    volumeLabel.setBounds (bottom.removeFromRight (52));

    r.removeFromTop (10);
    r.removeFromBottom (10);
    auto left = r.removeFromLeft (386).withTrimmedLeft (10).reduced (12, 10);
    r.removeFromLeft (8);
    auto right = r.withTrimmedRight (10);

    // 1. Harmony
    harmonyHeading.setBounds (left.removeFromTop (20));
    left.removeFromTop (4);
    {
        auto row = left.removeFromTop (28);
        chordsModeButton.setBounds (row.removeFromLeft (row.getWidth() * 3 / 5).withTrimmedRight (3));
        scaleModeButton.setBounds (row.withTrimmedLeft (3));
    }
    left.removeFromTop (8);
    const bool scale = proc.isScaleMode();
    auto harmonyArea = left.removeFromTop (178);
    if (! scale)
    {
        chordEditor.setBounds (harmonyArea.removeFromTop (70));
        chordHint.setBounds (harmonyArea.removeFromTop (30));
        harmonyArea.removeFromTop (4);
        auto row = harmonyArea.removeFromTop (26);
        presetBox.setBounds (row.removeFromLeft (170));
        presetKeyLabel.setBounds (row.removeFromLeft (22));
        presetKeyBox.setBounds (row.removeFromLeft (62));
        row.removeFromLeft (6);
        loadMidiButton.setBounds (row);
        harmonyArea.removeFromTop (6);
        harmonyInfo.setBounds (harmonyArea);
    }
    else
    {
        auto row = harmonyArea.removeFromTop (26);
        keyLabel.setBounds (row.removeFromLeft (46));
        keyBox.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (10);
        loadMidiButton.setBounds (row);
        harmonyArea.removeFromTop (8);
        row = harmonyArea.removeFromTop (26);
        scaleLabel.setBounds (row.removeFromLeft (46));
        scaleBox.setBounds (row);
        harmonyArea.removeFromTop (8);
        harmonyInfo.setBounds (harmonyArea.removeFromTop (60));
    }
    for (juce::Component* c : { (juce::Component*) &chordEditor, (juce::Component*) &chordHint, (juce::Component*) &presetBox,
                                (juce::Component*) &presetKeyLabel, (juce::Component*) &presetKeyBox })
        c->setVisible (! scale);
    for (juce::Component* c : { (juce::Component*) &keyLabel, (juce::Component*) &keyBox, (juce::Component*) &scaleLabel, (juce::Component*) &scaleBox })
        c->setVisible (scale);

    // 2. Instrument
    left.removeFromTop (8);
    instrumentHeading.setBounds (left.removeFromTop (20));
    left.removeFromTop (4);
    {
        auto row = left.removeFromTop (38);
        const int bw = row.getWidth() / imp::numInstruments;
        for (auto& b : instrumentButtons)
            b.setBounds (row.removeFromLeft (bw).reduced (2, 0));
    }
    left.removeFromTop (4);
    instrumentBlurb.setBounds (left.removeFromTop (50));

    // 3. Feel
    left.removeFromTop (8);
    feelHeading.setBounds (left.removeFromTop (20));
    left.removeFromTop (4);
    auto feelRow = [&left] (juce::Label& l, juce::Component& c) {
        auto row = left.removeFromTop (26);
        l.setBounds (row.removeFromLeft (74));
        c.setBounds (row);
        left.removeFromTop (6);
    };
    feelRow (densityLabel, densityBox);
    feelRow (humanizeLabel, humanizeSlider);
    feelRow (swingLabel, swingSlider);
    left.removeFromTop (4);
    generateButton.setBounds (left.removeFromTop (40).reduced (0, 0));

    // Roll
    rollHeading.setBounds (right.removeFromTop (18));
    roll.setBounds (right);
}

bool PlayAlongEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey && ! chordEditor.hasKeyboardFocus (true))
    {
        proc.setPreviewPlaying (! proc.isPreviewPlaying());
        return true;
    }
    return false;
}

bool PlayAlongEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("mid;midi"))
            return true;
    return false;
}

void PlayAlongEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileOver = false;
    for (const auto& path : files)
    {
        const juce::File f (path);
        if (! f.hasFileExtension ("mid;midi"))
            continue;
        juce::String msg;
        proc.importMidiFile (f, msg);
        showMessage (msg);
        chordEditor.setText (proc.getChordText(), false);
        break;
    }
    refreshAll();
    repaint();
}

void PlayAlongEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshAll(); }

void PlayAlongEditor::refreshAll()
{
    const bool scale = proc.isScaleMode();
    chordsModeButton.setToggleState (! scale, juce::dontSendNotification);
    scaleModeButton.setToggleState (scale, juce::dontSendNotification);
    const auto inst = proc.getInstrument();
    for (int i = 0; i < imp::numInstruments; ++i)
        instrumentButtons[(size_t) i].setToggleState ((int) inst == i, juce::dontSendNotification);
    instrumentBlurb.setText (imp::instrumentStyleBlurb (inst), juce::dontSendNotification);

    if (proc.getChordError().isNotEmpty() && ! scale)
    {
        harmonyInfo.setText (proc.getChordError() + "\nThe last good progression is still in use.", juce::dontSendNotification);
        harmonyInfo.setColour (juce::Label::textColourId, juce::Colour (0xffff7a7a));
    }
    else
    {
        harmonyInfo.setText (proc.harmonySummary(), juce::dontSendNotification);
        harmonyInfo.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
    }
    if (! chordEditor.hasKeyboardFocus (true) && proc.getChordError().isEmpty())
        chordEditor.setText (proc.getChordText(), false);

    hearChordsToggle.setEnabled (inst != imp::Instrument::piano);
    hearChordsToggle.setTooltip (inst == imp::Instrument::piano ? "The piano's left hand already plays the chords" : "Play the chords softly under the solo (preview only)");
    prevTake.setEnabled (proc.canGoBack());
    nextTake.setEnabled (proc.canGoForward());
    takeLabel.setText ("Take " + juce::String (proc.getTakeNumber()) + " of " + juce::String (proc.getTakeCount()), juce::dontSendNotification);
    roll.refresh();
    resized();
}

void PlayAlongEditor::timerCallback()
{
    roll.setPlayhead (proc.getPlayPositionBeats());
    const bool running = proc.isPreviewPlaying() && ! proc.isHostPlaying();
    playButton.setButtonText (running ? "Stop" : "Play");
    playButton.setColour (juce::TextButton::buttonColourId, running ? accent.withAlpha (0.8f) : juce::Colour (0xff2b2f3a));
    juce::String s;
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() < messageUntil)
        s = message;
    else
    {
        s = juce::String (proc.getPerformance().summary) + "   |   " + juce::String (proc.getHostBpm(), 0) + " BPM"
          + (proc.isHostPlaying() ? "  (following FL Studio)" : "");
    }
    status.setText (s, juce::dontSendNotification);
}
