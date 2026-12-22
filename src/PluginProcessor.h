// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/AudioEngine.h"
#include "core/Parameters.h"
#include "core/SatModulationStore.h"
#include "core/UndoHistory.h"
#include "presets/PresetManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>

namespace pm
{

/**
    The JUCE AudioProcessor: owns the parameters and the audio engine, handles bus layouts and
    saves/restores the plugin state in the FL Studio project.
*/
class PMelodiesProcessor final : public juce::AudioProcessor,
                                 private juce::ValueTree::Listener
{
public:
    /**
        Version of the saved-state format. Increase it and extend migrateState() when it changes.
        2: the chain order moved from the "chainOrder" parameter to the chainOrder property.
        3: the saturation's modulation ("SatModulation" child; absent in older states = none).
        4: the EQ character is per band (eqB<n>Character); the global "eqCharacter" is migrated.
    */
    static constexpr int stateVersion = 4;

    static inline const juce::Identifier stateType { "PMelodiesState" };
    static inline const juce::Identifier stateVersionProperty { "stateVersion" };
    static inline const juce::Identifier pluginVersionProperty { "pluginVersion" };
    static inline const juce::Identifier selectedModuleProperty { "selectedModule" };
    static inline const juce::Identifier eqAnalyzerProperty { "eqAnalyzer" };
    static inline const juce::Identifier eqRangeProperty { "eqRange" };
    static inline const juce::Identifier chainOrderProperty { "chainOrder" };
    static inline const juce::Identifier abSlotsType { "ABSlots" };
    static inline const juce::Identifier activeSlotProperty { "activeSlot" };

    /** EQ analyser source, as in the selector: Pre, Post or Off. */
    enum class EqAnalyzer
    {
        pre = 0,
        post = 1,
        off = 2
    };

    PMelodiesProcessor();
    ~PMelodiesProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // P.Melodies
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    AudioEngine& getEngine() noexcept { return engine; }

    /** Module shown in the right panel (interface state, saved with the project). Message thread. */
    ModuleId getSelectedModule() const;
    void setSelectedModule (ModuleId id);

    /**
        Order of the module chain. It is part of the state (projects, and presets and undo from
        phase 5) but not an automatable parameter (§12, 2026-11-11). Set it on the message thread;
        it reaches the audio thread lock-free and the chain crossfades to it without clicks.
    */
    chain::Order getChainOrder() const noexcept { return chain::unpack (packedChainOrder.load()); }
    void setChainOrder (const chain::Order& order);

    /**
        EQ display settings (§12): saved with the project, not plugin parameters, and loading a
        preset does not change them. Message thread.
    */
    EqAnalyzer getEqAnalyzer() const;
    void setEqAnalyzer (EqAnalyzer mode);

    /** Gain scales of the EQ display, in dB (±6, ±12 or ±30). ±12 by default. */
    static constexpr std::array<int, 3> eqRangesDb { 6, 12, 30 };
    int getEqRangeDb() const;
    /** Snaps to the smallest scale that holds rangeDb. */
    void setEqRangeDb (int rangeDb);
    /** Index of the current scale in eqRangesDb. */
    int getEqRangeIndex() const;

    /**
        Band heard in solo in the EQ (-1 for none). Interface state, not a plugin parameter: it is
        not automated and not saved (§12). Any thread.
    */
    void setEqSoloBand (int band) noexcept { eqSoloBand.store (band); }
    int getEqSoloBand() const noexcept { return eqSoloBand.load(); }

    /**
        Compressor "Escuchar": plays the signal that drives the compressor. Interface state like
        the EQ solo: not automated and not saved (§12). Any thread.
    */
    void setCompressorListen (bool shouldListen) noexcept { compressorListen.store (shouldListen); }
    bool isCompressorListening() const noexcept { return compressorListen.load(); }

    /**
        Saturation bands heard in solo (bit b = band b; several at once). Interface state like the
        EQ solo: not automated and not saved (§12). Any thread.
    */
    void setSaturationSoloMask (std::uint32_t mask) noexcept { saturationSolo.store (mask); }
    std::uint32_t getSaturationSoloMask() const noexcept { return saturationSolo.load(); }

    /**
        The saturation's modulation (sources and slots, §12): part of the state, not parameters.
        Edit it on the message thread; it reaches the audio thread lock-free.
    */
    SatModulationStore& getSatModulation() noexcept { return satModulation; }

    /**
        Saturation "Escuchar": the source whose input is heard (-1 for none). Interface state like
        the EQ solo: not automated and not saved. Any thread.
    */
    void setSaturationListenSource (int source) noexcept { saturationListen.store (source); }
    int getSaturationListenSource() const noexcept { return saturationListen.load(); }

    /** What the saturation's modulation is doing now (sources, destinations), for the interface. */
    sat::mod::Monitor& getSaturationMonitor() noexcept { return engine.getSaturationModulation(); }

    /**
        A/B comparison (§12, phase 5 answer 5): two complete sounds. The active one is the plugin's
        live state; the other is kept as a sound tree. Both are saved with the project, and the
        slot last used is active on reopening. Message thread.
    */
    int getActiveSlot() const;               // 0 = A, 1 = B
    void switchToSlot (int slot);            // not an undo step
    void copyActiveSlotToOther();            // an undo step
    /** The inactive slot's sound; invalid while it was never set (then it equals the active one). */
    juce::ValueTree getOtherSlotSound() const;
    void setOtherSlotSound (const juce::ValueTree& sound);

    /** Undo and redo (message thread; kept while the window is closed, not saved). */
    UndoHistory& getHistory() noexcept { return history; }

    /** Presets: the library, the current preset and the browser's filter (message thread). */
    presets::Manager& getPresets();

    /** Tests point the user presets to a scratch folder (call before getPresets()). */
    static void setUserPresetFolderForTesting (const juce::File& folder);

    /** Reported latency in milliseconds, for the footer. */
    double getLatencyMilliseconds() const noexcept;

    /** Fills missing parameters with their defaults and upgrades older state versions. */
    static void migrateState (juce::ValueTree& tree, const juce::AudioProcessor& processor);

private:
    static BusesProperties makeBusesProperties();
    void applyEqAnalyzer();

    /**
        Parameters plus the chain order, the solos and the saturation's modulation, as the engine
        reads them each block (audio thread; also prepareToPlay(), never at the same time).
    */
    EngineParameters readEngineParameters() noexcept;

    /** Copies the order from the state tree to the audio thread. */
    void syncChainOrder();

    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property) override;
    void valueTreeRedirected (juce::ValueTree& tree) override;

    juce::AudioProcessorValueTreeState state;
    SatModulationStore satModulation { state.state };
    std::atomic<int> eqSoloBand { -1 };
    std::atomic<int> saturationListen { -1 };
    std::atomic<bool> compressorListen { false };
    std::atomic<std::uint32_t> saturationSolo { 0 };
    param::ParameterReader reader;
    AudioEngine engine;
    std::atomic<std::uint64_t> packedChainOrder { chain::pack (chain::defaultOrder()) };
    UndoHistory history { *this }; // after the state: it listens to the parameters and the modulation
    std::unique_ptr<presets::Manager> presetManager; // created on first use (it reads the preset folder)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PMelodiesProcessor)
};

} // namespace pm
