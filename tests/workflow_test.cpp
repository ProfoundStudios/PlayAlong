// Runs PlayAlong's processor and editor in-process the way a user would: types
// a chord progression, picks each instrument, asks for new ideas and goes back
// to earlier takes, switches to a scale, picks a preset, plays in sync with a
// host transport, exports and re-imports MIDI, and saves and reloads the state.
// Optionally renders the editor to a PNG.
// Usage: PlayAlongWorkflowTest out-state.bin [screenshot.png]   (needs a display)
#include "host_common.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

#include <set>

namespace
{
void pump (int ms = 40) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

void setChoice (PlayAlongProcessor& p, const char* id, const juce::String& text)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->getValueForText (text));
    pump();
}

struct MidiSummary
{
    int notes = 0, distinctVel = 0, cc = 0, tracks = 0;
    double end = 0.0;
};

MidiSummary readMidi (const juce::File& f)
{
    MidiSummary s;
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
        return s;
    s.tracks = mf.getNumTracks();
    std::set<int> vels;
    const double tpq = mf.getTimeFormat();
    for (int t = 0; t < mf.getNumTracks(); ++t)
        for (const auto* e : *mf.getTrack (t))
        {
            if (e->message.isNoteOn())
            {
                ++s.notes;
                vels.insert (e->message.getVelocity());
            }
            if (e->message.isController())
                ++s.cc;
            s.end = std::max (s.end, e->message.getTimeStamp() / tpq);
        }
    s.distinctVel = (int) vels.size();
    return s;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
        return 2;
    juce::ScopedJuceInitialiser_GUI gui;

    PlayAlongProcessor proc;
    FakePlayHead ph;
    ph.playing = false;
    proc.setPlayHead (&ph);
    proc.prepareToPlay (sr, block);
    run (proc, ph, 0.05);
    pump();

    std::unique_ptr<PlayAlongEditor> editor (dynamic_cast<PlayAlongEditor*> (proc.createEditor()));
    check (editor != nullptr, "editor created");
    editor->setSize (1180, 740);

    std::printf ("Type a chord progression\n");
    auto& ed = editor->getChordEditor();
    ed.setText ("Dm7 G7 | Cmaj7 | Am7 | D7 G7 |", false);
    editor->commitChordText();
    pump();
    check (proc.getChordError().isEmpty(), "progression accepted");
    check (proc.getChordBars() == 4, "4 bars (" + juce::String (proc.getChordBars()) + ")");
    check (juce::String (proc.currentKey().name()) == "C Major (Ionian)", "key detected: " + juce::String (proc.currentKey().name()));
    const auto& perf = proc.getPerformance();
    check (perf.lengthBeats == 64.0 && ! perf.notes.empty(), "16-bar solo written: " + juce::String (perf.summary));
    check (perf.chords.size() >= 16 && perf.chords.front().symbol.text == "Dm7", "chords repeat to fill 16 bars (" + juce::String ((int) perf.chords.size()) + " chord changes)");

    ed.setText ("Dm7 Xq7 C", false);
    editor->commitChordText();
    check (proc.getChordError().contains ("Xq7"), "a typo is reported: " + proc.getChordError());
    check (proc.getChordBars() == 4, "and the last good progression stays");
    ed.setText ("Dm7 G7 | Cmaj7 | Am7 | D7 G7 |", false);
    editor->commitChordText();

    std::printf ("Pick each instrument\n");
    std::vector<std::vector<imp::Note>> byInst;
    for (int i = 0; i < imp::numInstruments; ++i)
    {
        editor->getInstrumentButton (i).triggerClick();
        pump (60);
        check ((int) proc.getInstrument() == i, juce::String ("clicked ") + imp::instrumentName ((imp::Instrument) i));
        const auto range = imp::instrumentRange ((imp::Instrument) i);
        bool inRange = true;
        std::set<int> vels;
        for (const auto& n : proc.getPerformance().notes)
        {
            inRange = inRange && n.pitch >= range.low && n.pitch <= range.high;
            vels.insert (n.velocity);
        }
        check (inRange && vels.size() >= 15, juce::String ("  ") + proc.getPerformance().summary);
        byInst.push_back (proc.getPerformance().notes);
    }
    check (byInst[0] != byInst[1] && byInst[2] != byInst[3], "each instrument gets its own solo");

    std::printf ("New ideas and takes\n");
    editor->getInstrumentButton (0).triggerClick();
    pump (60);
    const auto take1 = proc.getPerformance().notes;
    editor->getNewIdeaButton().triggerClick();
    pump();
    check (proc.getTakeNumber() == 2 && proc.getPerformance().notes != take1, "New idea writes take 2");
    const auto take2 = proc.getPerformance().notes;
    proc.previousTake();
    check (proc.getTakeNumber() == 1 && proc.getPerformance().notes == take1, "< goes back to take 1, note for note");
    proc.nextTake();
    check (proc.getPerformance().notes == take2, "> returns to take 2");

    std::printf ("Feel\n");
    setChoice (proc, ParamIDs::humanize, "0");
    bool grid = true;
    for (const auto& n : proc.getPerformance().notes)
        if (n.part == 0)
            grid = grid && std::abs (n.start * 12.0 - std::round (n.start * 12.0)) < 0.02;
    check (grid, "Humanize 0: notes on the grid");
    setChoice (proc, ParamIDs::humanize, "70");
    setChoice (proc, ParamIDs::density, "Busy");
    const size_t busy = proc.getPerformance().notes.size();
    setChoice (proc, ParamIDs::density, "Calm");
    const size_t calm = proc.getPerformance().notes.size();
    check (busy > calm, "Busy has more notes than Calm (" + juce::String ((int) busy) + " vs " + juce::String ((int) calm) + ")");
    setChoice (proc, ParamIDs::density, "Flowing");

    std::printf ("Scale mode and presets\n");
    editor->getModeButton (1).triggerClick();
    pump();
    setChoice (proc, ParamIDs::key, "E");
    setChoice (proc, ParamIDs::scale, "Minor Blues");
    check (proc.isScaleMode() && juce::String (proc.currentKey().name()) == "E Minor Blues", "scale: " + proc.harmonySummary());
    {
        const auto k = proc.currentKey();
        bool inScale = true;
        int outside = 0;
        for (const auto& n : proc.getPerformance().notes)
            if (n.part == 0 && ! k.contains (n.pitch))
                ++outside;
        inScale = outside <= (int) proc.getPerformance().notes.size() / 8;
        check (inScale, "the solo stays in the scale (" + juce::String (outside) + " passing notes outside)");
    }
    setChoice (proc, ParamIDs::key, "A");
    editor->getPresetBox().setSelectedId (1, juce::sendNotificationSync);
    pump();
    check (! proc.isScaleMode() && proc.getChordText() == "Bm7 | E7 | Amaj7 | Amaj7", "preset ii-V-I in A: " + proc.getChordText());
    check (ed.getText() == proc.getChordText(), "the text box shows the preset");

    std::printf ("Play in sync with the host\n");
    setChoice (proc, ParamIDs::midiOut, "On");
    ph.playing = true;
    ph.pos = 0;
    auto r = run (proc, ph, 8.0);
    int ons = 0, ccs = 0;
    for (const auto& [t, m] : r.midiOut)
    {
        ons += m.isNoteOn() ? 1 : 0;
        ccs += m.isController() ? 1 : 0;
    }
    int expected = 0;
    for (const auto& n : proc.getPerformance().notes)
        expected += n.start < 16.0 - 1e-6 ? 1 : 0;
    check (rms (r.left, 0.0, 8.0) > 0.003, "the violin preview sounds");
    check (std::abs (ons - expected) <= 2, "MIDI out sends the solo in time (" + juce::String (ons) + " notes in 4 bars, expected " + juce::String (expected) + ")");
    check (ccs > 10, "and the string dynamics (" + juce::String (ccs) + " controller messages)");
    ph.playing = false;
    run (proc, ph, 2.0);
    setChoice (proc, ParamIDs::midiOut, "Off");

    std::printf ("MIDI export\n");
    auto solo = proc.writeMidiToTempFile (ExportWhat::solo);
    auto ms = readMidi (solo);
    check (solo.existsAsFile() && ms.notes == (int) proc.getPerformance().notes.size(), "solo file: " + solo.getFileName() + ", " + juce::String (ms.notes) + " notes");
    check (ms.distinctVel >= 15, "exported velocities are humanised (" + juce::String (ms.distinctVel) + " different values)");
    check (ms.cc > 30 && ms.end <= 64.6 + 1e-9, "with dynamics controllers, 16 bars long");
    auto both = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PlayAlong-both.mid");
    check (proc.saveMidi (both, ExportWhat::both) && readMidi (both).tracks == 2, "Save MIDI with chords: two tracks");
    auto chordsFile = proc.writeMidiToTempFile (ExportWhat::chords);
    check (readMidi (chordsFile).notes == (int) proc.getPerformance().backing.size(), "chords file");

    std::printf ("MIDI import\n");
    proc.setChordText ("C");
    juce::String msg;
    const bool imported = proc.importMidiFile (chordsFile, msg);
    check (imported, "drop the chords file back in: " + msg);
    check (proc.getChordText().startsWith ("Bm7 | E7 | Amaj7"), "progression read back: " + proc.getChordText().substring (0, 40));
    // A melody sets the scale.
    juce::MidiMessageSequence mel;
    const int dorian[] { 62, 64, 65, 67, 69, 71, 72, 74, 72, 69, 67, 65, 64, 62 };
    for (int i = 0; i < 14; ++i)
    {
        mel.addEvent (juce::MidiMessage::noteOn (1, dorian[i], (juce::uint8) 90), i * 480.0);
        mel.addEvent (juce::MidiMessage::noteOff (1, dorian[i]), i * 480.0 + 400.0);
    }
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (960);
    mf.addTrack (mel);
    const bool melOk = proc.importMidi (mf, msg);
    check (melOk && proc.isScaleMode(), "a melody switches to its scale: " + msg);
    proc.setScaleMode (false);
    pump();

    std::printf ("Size and state\n");
    editor->setUiScale (1.25f);
    check (proc.ui.scale == 1.25f && editor->getWidth() >= 1300, "Size 125%");
    editor->setUiScale (1.0f);
    editor->getInstrumentButton (3).triggerClick();
    pump (60);
    const auto before = proc.getPerformance().notes;
    juce::MemoryBlock st;
    proc.getStateInformation (st);
    {
        PlayAlongProcessor p2;
        p2.setPlayHead (&ph);
        p2.prepareToPlay (sr, block);
        p2.setStateInformation (st.getData(), (int) st.getSize());
        pump();
        check (p2.getInstrument() == imp::Instrument::guitar && p2.getChordText() == proc.getChordText() && p2.getTakeNumber() == proc.getTakeNumber(),
               "reload: instrument, chords and take restored");
        check (p2.getPerformance().notes == before, "reload: the same solo, note for note");
    }
    // The host test plays this state: violin over a pop progression.
    editor->getInstrumentButton (0).triggerClick();
    proc.setChordText ("Am | F | C | G");
    pump (60);
    juce::MemoryBlock out;
    proc.getStateInformation (out);
    juce::File (argv[1]).replaceWithData (out.getData(), out.getSize());

    if (argc > 2)
    {
        editor->getInstrumentButton (0).triggerClick();
        proc.setChordText ("Am7 | D7 | Gmaj7 | Cmaj7 | F#m7b5 | B7 | Em | Em");
        pump (100);
        editor->getChordEditor().setText (proc.getChordText(), false);
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        juce::File png (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (img, os);
        check (png.getSize() > 10000, "screenshot " + png.getFileName());
    }

    editor.reset();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
