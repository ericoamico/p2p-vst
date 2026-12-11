#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

/**
    Janela do plugin. Pensada para leitor de tela (NVDA, JAWS, Narrador com OSARA no REAPER)
    e uso só com teclado: todo controle tem nome e descrição, Tab percorre na ordem visual
    e as mudanças de conexão são anunciadas.
*/
class P2PMasterSendEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit P2PMasterSendEditor (P2PMasterSendProcessor&);
    ~P2PMasterSendEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyPort();
    juce::String statusText() const;

    P2PMasterSendProcessor& owner;

    juce::Label title;
    juce::ToggleButton sendToggle;
    juce::ToggleButton captureAllToggle;
    juce::Label gainLabel;
    juce::Slider gainSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label portLabel;
    juce::TextEditor portEditor;
    juce::Label status;
    juce::Label help;

    juce::AudioProcessorValueTreeState::ButtonAttachment sendAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment captureAllAttachment;
    juce::AudioProcessorValueTreeState::SliderAttachment gainAttachment;

    juce::String lastStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (P2PMasterSendEditor)
};
