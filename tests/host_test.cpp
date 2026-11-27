// Loads the built PlayAlong.vst3 like a DAW would: scan, instantiate as an
// instrument, parameters, editor, MIDI keyboard input, loading a project state
// and playing the solo in sync, and save/reload through the wrapper.
// Usage: PlayAlongHostTest PlayAlong.vst3 state.bin   (needs a display)
#include "host_common.h"

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf ("usage: %s PlayAlong.vst3 state.bin\n", argv[0]);
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;

    juce::AudioPluginFormatManager fm;
    fm.addDefaultFormats();
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::File (argv[1]).getFullPathName());
    check (types.size() == 1, "VST3 scanned: " + juce::String (types.size()) + " plugin(s)");
    if (types.isEmpty())
        return 1;
    std::printf ("  %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(), types[0]->category.toRawUTF8());
    check (types[0]->isInstrument, "registers as an instrument (FL Studio: Channel rack)");

    juce::String err;
    auto plugin = fm.createPluginInstance (*types[0], sr, block, err);
    check (plugin != nullptr, "instantiated " + err);
    if (plugin == nullptr)
        return 1;

    FakePlayHead ph;
    ph.playing = false;
    plugin->setPlayHead (&ph);
    plugin->enableAllBuses();
    plugin->prepareToPlay (sr, block);
    check (plugin->getTotalNumInputChannels() == 0 && plugin->getTotalNumOutputChannels() == 2, "no audio in, stereo out");
    check (plugin->acceptsMidi(), "accepts MIDI");
    check (plugin->getParameters().size() >= 10, "parameters exposed: " + juce::String (plugin->getParameters().size()));
    for (auto* prm : plugin->getParameters())
        std::printf ("    param: %s = %s\n", prm->getName (40).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());

    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorIfNeeded());
        check (editor != nullptr && editor->getWidth() > 800, "editor created (" + juce::String (editor != nullptr ? editor->getWidth() : 0) + " px wide)");
    }

    auto silent = run (*plugin, ph, 0.5);
    check (rms (silent.left, 0.0, 0.5) < 1e-6, "silent while stopped");
    auto keys = run (*plugin, ph, 1.0, { { 0, juce::MidiMessage::noteOn (1, 76, (juce::uint8) 100) }, { 30000, juce::MidiMessage::noteOff (1, 76) } });
    check (rms (keys.left, 0.2, 0.6) > 0.005, "a MIDI note plays the built-in instrument");

    juce::MemoryBlock state;
    check (juce::File (argv[2]).loadFileAsData (state) && state.getSize() > 100, "read saved state");
    {
        juce::XmlElement xml ("VST3PluginState");
        xml.createNewChildElement ("IComponent")->addTextElement (state.toBase64Encoding());
        juce::MemoryBlock hostState;
        juce::AudioProcessor::copyXmlToBinary (xml, hostState);
        plugin->setStateInformation (hostState.getData(), (int) hostState.getSize());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    run (*plugin, ph, 2.5);
    ph.playing = true;
    ph.pos = 0;
    auto a = run (*plugin, ph, 16.0);
    bool all = true;
    for (int w = 0; w < 4; ++w)
    {
        const double e = rms (a.left, w * 4.0, w * 4.0 + 4.0);
        std::printf ("    bars %d-%d rms %.4f\n", w * 2 + 1, w * 2 + 2, e);
        all = all && e > 0.004;
    }
    check (all, "the loaded solo plays in sync with the transport");

    juce::MemoryBlock saved;
    plugin->getStateInformation (saved);
    auto plugin2 = fm.createPluginInstance (*types[0], sr, block, err);
    plugin2->setPlayHead (&ph);
    plugin2->enableAllBuses();
    plugin2->prepareToPlay (sr, block);
    plugin2->setStateInformation (saved.getData(), (int) saved.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    ph.pos = 0;
    auto b = run (*plugin2, ph, 16.0);
    // Compare loudness envelopes (50 ms windows): the notes must match; oscillator phases may not.
    double diff = 0.0, ref = 0.0;
    for (double t = 0.0; t + 0.05 <= 16.0; t += 0.05)
    {
        const double ea = rms (a.left, t, t + 0.05), eb = rms (b.left, t, t + 0.05);
        diff += std::abs (ea - eb);
        ref += ea;
    }
    check (ref > 0.0 && diff / ref < 0.2, "reloaded instance plays the same solo (envelope difference " + juce::String (diff / juce::jmax (1e-9, ref), 3) + ")");
    plugin2.reset();

    ph.playing = false;
    auto stopped = run (*plugin, ph, 3.5);
    check (rms (stopped.left, 3.0, 3.5) < 1e-3, "transport stopped: notes released");

    plugin->releaseResources();
    plugin.reset();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
