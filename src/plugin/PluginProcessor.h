#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/System.h"

class PF50Processor : public juce::AudioProcessor
{
public:
    PF50Processor();
    ~PF50Processor() override = default;

    void prepareToPlay (double sr, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- patch (cable) operations, callable from the UI thread ----
    bool addCable (int mA, int jA, int mB, int jB);
    void removeCablesAt (int m, int j);
    void removeCable (const pf50::Cable& c);
    // put a cable back at a given position in the creation order (used when a
    // picked-up cable is dropped back or on an invalid target, so its place in
    // the most-recent-first stacks is unchanged)
    bool restoreCable (const pf50::Cable& c, int orderIndex);
    void clearAllCables();
    std::vector<pf50::Cable> cableSnapshot();
    int cableVersion() const noexcept { return cableVer.load(); }
    void loadFactoryPatch (int index); // 0..n
    static juce::StringArray factoryPatchNames();

    // ---- user presets: .pf50preset JSON files, src/engine/PatchFile.h ----
    // Full patch (every param + cables, never the window). Default folder:
    // ~/Music/Renky Denk Audio/Paperface 50/Presets (created on first save), shared
    // by the instrument and FX versions. Message-thread calls.
    static juce::File defaultUserPresetFolder();
    juce::File getUserPresetFolder() const { return userPresetFolder; }
    void setUserPresetFolder (const juce::File& f) { userPresetFolder = f; } // tests
    juce::Array<juce::File> userPresetFiles() const;            // sorted by name
    juce::File userPresetFileFor (const juce::String& name) const;
    bool saveUserPreset (const juce::File& file, const juce::String& name, juce::String& error);
    // all-or-nothing: a bad / foreign / newer file changes nothing and returns false
    bool loadUserPreset (const juce::File& file, juce::String& error);

    // what the header shows: the factory patch (index >= 0) or user preset last
    // loaded or saved, and whether the panel has been changed since
    struct PresetLabel { int factory = 0; juce::String user; };
    PresetLabel getPresetLabel() const;
    void clearUserPresetName();              // its file was deleted
    bool isPresetModified();

    // editor window: panel zoom, saved with the session
    float getEditorZoom() const noexcept { return editorZoom.load(); }   // 0 = never opened
    void  setEditorZoom (float z) noexcept { editorZoom.store (z); }

    // momentary panel buttons (UI thread → audio thread)
    void setMomentary (pf50::Module* m, int ctlIdx, bool down);

    pf50::System sys;
    juce::AudioProcessorValueTreeState apvts;
    juce::SpinLock engineLock;

    static juce::String paramID (const pf50::Module& m, int ctlIdx);

private:
    juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void applyParams (int blockSamples);
    void updateLatency();
    juce::ValueTree cablesToTree();
    void cablesFromTree (const juce::ValueTree&);

    std::vector<std::atomic<float>*> paramPtrs; // aligned with module ctl order
    struct MomentaryFlag { pf50::Module* mod; int ctl; std::atomic<bool> down { false }; };
    std::vector<std::unique_ptr<MomentaryFlag>> momentaries;

    void resetAllParams();
    std::vector<float> currentValues() const;
    void markPreset (int factory, const juce::String& user, bool modified = false);

    std::atomic<int> cableVer { 0 };
    std::atomic<float> editorZoom { 0.0f };
    juce::File userPresetFolder { defaultUserPresetFolder() };
    mutable juce::CriticalSection presetLock; // guards the four fields below
    PresetLabel presetLabel;
    std::vector<float> presetValues;          // the panel as last loaded / saved
    std::vector<pf50::Cable> presetCables;
    bool presetWasModified = false;           // restored from a session saved that way
    std::atomic<bool> snapParams { true };
    int heldNote = -1; float heldVel = 0;
    juce::SortedSet<int> notesDown;
    double clockPhase = 0; bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PF50Processor)
};
