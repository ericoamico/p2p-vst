#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff1e2430 };
const juce::Colour text { 0xffe6e9ef };
const juce::Colour muted { 0xffb4bac4 };   // contraste > 4,5:1 sobre o fundo
const juce::Colour connected { 0xff4ade80 };
} // namespace

P2PMasterSendEditor::P2PMasterSendEditor (P2PMasterSendProcessor& p)
    : AudioProcessorEditor (p),
      owner (p),
      sendAttachment (p.getState(), P2PMasterSendProcessor::sendParamId, sendToggle),
      gainAttachment (p.getState(), P2PMasterSendProcessor::gainParamId, gainSlider)
{
    setTitle ("P2P Master Send");
    setDescription ("Envia a master do REAPER para a sala do P2P Call.");

    title.setText ("P2P Master Send", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (title);

    sendToggle.setTitle ("Enviar a master para a sala");
    sendToggle.setHelpText ("Quando marcado, o que toca na master do REAPER vai para todos da sala do P2P Call.");
    sendToggle.setColour (juce::ToggleButton::textColourId, text);
    sendToggle.setColour (juce::ToggleButton::tickColourId, connected);
    sendToggle.setExplicitFocusOrder (1);
    addAndMakeVisible (sendToggle);

    gainLabel.setText ("Volume do envio (dB)", juce::dontSendNotification);
    gainLabel.setColour (juce::Label::textColourId, text);
    gainLabel.attachToComponent (&gainSlider, true);
    addAndMakeVisible (gainLabel);

    gainSlider.setTitle ("Volume do envio");
    gainSlider.setHelpText ("Volume da master que vai para a sala, de -60 a +12 dB. Não muda o que você ouve no REAPER.");
    gainSlider.setTextValueSuffix (" dB");
    gainSlider.setColour (juce::Slider::textBoxTextColourId, text);
    gainSlider.setExplicitFocusOrder (2);
    addAndMakeVisible (gainSlider);

    portLabel.setText ("Porta do P2P Call", juce::dontSendNotification);
    portLabel.setColour (juce::Label::textColourId, text);
    portLabel.attachToComponent (&portEditor, true);
    addAndMakeVisible (portLabel);

    portEditor.setTitle ("Porta do P2P Call");
    portEditor.setHelpText ("Porta local onde o P2P Call recebe o áudio. O padrão é 47800; só mude se mudou no app. Enter aplica.");
    portEditor.setInputRestrictions (5, "0123456789");
    portEditor.setText (juce::String (owner.getSender().getPort()), false);
    portEditor.setJustification (juce::Justification::centredLeft);
    portEditor.onReturnKey = [this] { applyPort(); };
    portEditor.onFocusLost = [this] { applyPort(); };
    portEditor.setExplicitFocusOrder (3);
    addAndMakeVisible (portEditor);

    status.setColour (juce::Label::textColourId, text);
    status.setFont (juce::FontOptions (16.0f));
    status.setTitle ("Status");
    status.setExplicitFocusOrder (4);
    status.setWantsKeyboardFocus (true); // dá para chegar no status com Tab e ouvir
    addAndMakeVisible (status);

    help.setText ("Coloque este plugin no FX da master do REAPER (de preferência por último). "
                  "Abra o P2P Call e entre na sala: a conexão é automática. "
                  "O microfone silenciado no P2P Call não corta a master.",
                  juce::dontSendNotification);
    help.setColour (juce::Label::textColourId, muted);
    help.setJustificationType (juce::Justification::topLeft);
    help.setExplicitFocusOrder (5);
    help.setWantsKeyboardFocus (true);
    addAndMakeVisible (help);

    setWantsKeyboardFocus (false);
    setSize (460, 280);

    lastStatus = statusText();
    status.setText (lastStatus, juce::dontSendNotification);
    startTimerHz (4);
}

P2PMasterSendEditor::~P2PMasterSendEditor()
{
    stopTimer();
}

void P2PMasterSendEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    // Indicador visual da conexão (o texto do status diz o mesmo para o leitor de tela).
    const bool isConnected = owner.getSender().getState() == p2p::MasterSender::State::Connected;
    auto dot = status.getBounds().withWidth (12).withSizeKeepingCentre (12, 12).translated (-20, 0).toFloat();
    g.setColour (isConnected ? connected : muted);
    g.fillEllipse (dot);
}

void P2PMasterSendEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (30));
    area.removeFromTop (8);

    sendToggle.setBounds (area.removeFromTop (28));
    area.removeFromTop (8);

    const int labelWidth = 170;
    gainSlider.setBounds (area.removeFromTop (28).withTrimmedLeft (labelWidth));
    area.removeFromTop (8);
    portEditor.setBounds (area.removeFromTop (26).withTrimmedLeft (labelWidth).withWidth (90));
    area.removeFromTop (12);

    status.setBounds (area.removeFromTop (24).withTrimmedLeft (24));
    area.removeFromTop (6);
    help.setBounds (area);
}

juce::String P2PMasterSendEditor::statusText() const
{
    switch (owner.getSender().getState())
    {
        case p2p::MasterSender::State::Disabled:   return "Envio desligado.";
        case p2p::MasterSender::State::Connecting: return "Procurando o P2P Call... abra o app.";
        case p2p::MasterSender::State::Connected:  return "Conectado: a master está indo para o P2P Call.";
    }
    return {};
}

void P2PMasterSendEditor::timerCallback()
{
    const auto now = statusText();
    if (now == lastStatus)
        return;

    lastStatus = now;
    status.setText (now, juce::dontSendNotification);
    repaint();

    // Equivalente à região "ao vivo" do app: anuncia sem mover o foco.
    juce::AccessibilityHandler::postAnnouncement (now, juce::AccessibilityHandler::AnnouncementPriority::medium);
}

void P2PMasterSendEditor::applyPort()
{
    const int port = portEditor.getText().getIntValue();
    if (port < 1 || port > 65535)
    {
        portEditor.setText (juce::String (owner.getSender().getPort()), false);
        juce::AccessibilityHandler::postAnnouncement ("Porta inválida. Use um número de 1 a 65535.",
                                                      juce::AccessibilityHandler::AnnouncementPriority::high);
        return;
    }
    if (port != owner.getSender().getPort())
        owner.setPort (port);
}
