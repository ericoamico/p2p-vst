#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "MasterSender.h"

/**
    "P2P Master Send": colocado no FX da master do REAPER, deixa o áudio passar sem alteração
    e envia uma cópia para o P2P Call, que soma essa cópia ao que vai para a sala.
*/
class P2PMasterSendProcessor final : public juce::AudioProcessor,
                                     private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr const char* sendParamId = "send";
    static constexpr const char* gainParamId = "gain";
    static constexpr const char* captureAllParamId = "captureAll";
    static constexpr const char* portPropertyId = "port";

    P2PMasterSendProcessor();
    ~P2PMasterSendProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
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

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    p2p::MasterSender& getSender() noexcept { return sender; }

    /** Troca a porta (salva no projeto). Chamado pela interface. */
    void setPort (int port);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    juce::AudioProcessorValueTreeState state;
    p2p::MasterSender sender;

    std::atomic<float>* gainDb = nullptr;
    float lastGain = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (P2PMasterSendProcessor)
};
