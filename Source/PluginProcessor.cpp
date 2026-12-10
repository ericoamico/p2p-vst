#include "PluginProcessor.h"
#include "PluginEditor.h"

P2PMasterSendProcessor::P2PMasterSendProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Entrada", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Saída", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "P2PMasterSend", createLayout())
{
    state.state.setProperty (portPropertyId, p2p::kDefaultPort, nullptr);
    gainDb = state.getRawParameterValue (gainParamId);
    state.addParameterListener (sendParamId, this);
    sender.setEnabled (state.getRawParameterValue (sendParamId)->load() >= 0.5f);
}

P2PMasterSendProcessor::~P2PMasterSendProcessor()
{
    state.removeParameterListener (sendParamId, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout P2PMasterSendProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Parâmetros com nomes claros: aparecem também na interface genérica do REAPER
    // (útil com leitor de tela / OSARA) e podem ser automatizados.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { sendParamId, 1 }, "Enviar para a sala", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { gainParamId, 1 }, "Volume do envio",
        juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

void P2PMasterSendProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == sendParamId)
        sender.setEnabled (newValue >= 0.5f);
}

void P2PMasterSendProcessor::prepareToPlay (double sampleRate, int)
{
    sender.setHostSampleRate (sampleRate);
    lastGain = juce::Decibels::decibelsToGain (gainDb->load(), -60.0f);
}

bool P2PMasterSendProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void P2PMasterSendProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = getTotalNumInputChannels();
    if (numSamples == 0 || numChannels == 0)
        return;

    // A master passa intacta; só uma cópia (com o volume do envio) vai para o P2P Call.
    const float targetGain = juce::Decibels::decibelsToGain (gainDb->load(), -60.0f);
    const float* left = buffer.getReadPointer (0);
    const float* right = buffer.getReadPointer (numChannels > 1 ? 1 : 0); // mono: mesmo sinal nos dois lados
    sender.push (left, right, numSamples, lastGain, targetGain);
    lastGain = targetGain;
}

void P2PMasterSendProcessor::setPort (int port)
{
    port = juce::jlimit (1, 65535, port);
    state.state.setProperty (portPropertyId, port, nullptr);
    sender.setPort (port);
}

void P2PMasterSendProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void P2PMasterSendProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            setPort ((int) state.state.getProperty (portPropertyId, p2p::kDefaultPort));
            sender.setEnabled (state.getRawParameterValue (sendParamId)->load() >= 0.5f);
        }
    }
}

juce::AudioProcessorEditor* P2PMasterSendProcessor::createEditor()
{
    return new P2PMasterSendEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new P2PMasterSendProcessor();
}
