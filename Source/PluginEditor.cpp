#include "PluginEditor.h"

#include "Text.h"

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
      captureAllAttachment (p.getState(), P2PMasterSendProcessor::captureAllParamId, captureAllToggle),
      gainAttachment (p.getState(), P2PMasterSendProcessor::gainParamId, gainSlider)
{
    setTitle ("P2P Master Send");
    setDescription (U8 ("Envia a master do REAPER para a sala do P2P Call."));

    title.setText ("P2P Master Send", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (title);

    sendToggle.setButtonText (U8 ("Enviar a master para a sala"));
    sendToggle.setTitle (U8 ("Enviar a master para a sala"));
    sendToggle.setHelpText (U8 ("Quando marcado, o que toca na master do REAPER vai para todos da sala do P2P Call."));
    sendToggle.setColour (juce::ToggleButton::textColourId, text);
    sendToggle.setColour (juce::ToggleButton::tickColourId, connected);
    sendToggle.setExplicitFocusOrder (1);
    addAndMakeVisible (sendToggle);

    captureAllToggle.setButtonText (U8 ("Incluir metrônomo e tudo que o REAPER toca"));
    captureAllToggle.setTitle (U8 ("Incluir metrônomo e tudo que o REAPER toca"));
    captureAllToggle.setHelpText (U8 ("O metrônomo e as prévias do Media Explorer não passam pelo FX da master. "
                                      "Marcado, o plugin envia tudo que sai do REAPER, inclusive eles. "
                                      "Não funciona com ASIO nem WASAPI exclusivo."));
    captureAllToggle.setColour (juce::ToggleButton::textColourId, text);
    captureAllToggle.setColour (juce::ToggleButton::tickColourId, connected);
    captureAllToggle.setExplicitFocusOrder (2);
    addAndMakeVisible (captureAllToggle);

    gainLabel.setText ("Volume do envio (dB)", juce::dontSendNotification);
    gainLabel.setColour (juce::Label::textColourId, text);
    gainLabel.attachToComponent (&gainSlider, true);
    addAndMakeVisible (gainLabel);

    gainSlider.setTitle ("Volume do envio");
    gainSlider.setHelpText (U8 ("Volume do que vai para a sala, de -60 a +12 dB. Não muda o que você ouve no REAPER."));
    gainSlider.setTextValueSuffix (" dB");
    gainSlider.setColour (juce::Slider::textBoxTextColourId, text);
    gainSlider.setExplicitFocusOrder (3);
    addAndMakeVisible (gainSlider);

    portLabel.setText ("Porta do P2P Call", juce::dontSendNotification);
    portLabel.setColour (juce::Label::textColourId, text);
    portLabel.attachToComponent (&portEditor, true);
    addAndMakeVisible (portLabel);

    portEditor.setTitle ("Porta do P2P Call");
    portEditor.setHelpText (U8 ("Porta local onde o P2P Call recebe o áudio. O padrão é 47800; só mude se mudou no app. Enter aplica."));
    portEditor.setInputRestrictions (5, "0123456789");
    portEditor.setText (juce::String (owner.getSender().getPort()), false);
    portEditor.setJustification (juce::Justification::centredLeft);
    portEditor.onReturnKey = [this] { applyPort(); };
    portEditor.onFocusLost = [this] { applyPort(); };
    portEditor.setExplicitFocusOrder (4);
    addAndMakeVisible (portEditor);

    status.setColour (juce::Label::textColourId, text);
    status.setFont (juce::FontOptions (16.0f));
    status.setJustificationType (juce::Justification::topLeft);
    status.setTitle ("Status");
    status.setExplicitFocusOrder (5);
    status.setWantsKeyboardFocus (true); // dá para chegar no status com Tab e ouvir
    addAndMakeVisible (status);

    help.setText (U8 ("Coloque este plugin no FX da master do REAPER (de preferência por último). "
                      "Abra o P2P Call e entre na sala: a conexão é automática. "
                      "O microfone silenciado no P2P Call não corta o envio."),
                  juce::dontSendNotification);
    help.setColour (juce::Label::textColourId, muted);
    help.setJustificationType (juce::Justification::topLeft);
    help.setExplicitFocusOrder (6);
    help.setWantsKeyboardFocus (true);
    addAndMakeVisible (help);

    setWantsKeyboardFocus (false);
    setSize (500, 350);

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
    auto dot = juce::Rectangle<float> (12.0f, 12.0f).withPosition ((float) status.getX() - 20.0f,
                                                                   (float) status.getY() + 5.0f);
    g.setColour (isConnected ? connected : muted);
    g.fillEllipse (dot);
}

void P2PMasterSendEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (30));
    area.removeFromTop (8);

    sendToggle.setBounds (area.removeFromTop (28));
    area.removeFromTop (4);
    captureAllToggle.setBounds (area.removeFromTop (28));
    area.removeFromTop (8);

    const int labelWidth = 170;
    gainSlider.setBounds (area.removeFromTop (28).withTrimmedLeft (labelWidth));
    area.removeFromTop (8);
    portEditor.setBounds (area.removeFromTop (26).withTrimmedLeft (labelWidth).withWidth (90));
    area.removeFromTop (12);

    status.setBounds (area.removeFromTop (48).withTrimmedLeft (24));
    area.removeFromTop (6);
    help.setBounds (area);
}

juce::String P2PMasterSendEditor::statusText() const
{
    auto& sender = owner.getSender();
    switch (sender.getState())
    {
        case p2p::MasterSender::State::Disabled:
            return U8 ("Envio desligado.");

        case p2p::MasterSender::State::Connecting:
            return U8 ("Procurando o P2P Call... abra o app.");

        case p2p::MasterSender::State::Connected:
        {
            if (sender.isCapturingAll())
                return U8 ("Conectado: enviando tudo que o REAPER toca, com o metrônomo.");

            const auto error = sender.getCaptureError();
            if (error.isNotEmpty())
                return U8 ("Conectado, mas só a master está indo: não foi possível incluir o metrônomo. ") + error;

            return U8 ("Conectado: a master está indo para o P2P Call.");
        }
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
        juce::AccessibilityHandler::postAnnouncement (U8 ("Porta inválida. Use um número de 1 a 65535."),
                                                      juce::AccessibilityHandler::AnnouncementPriority::high);
        return;
    }
    if (port != owner.getSender().getPort())
        owner.setPort (port);
}
