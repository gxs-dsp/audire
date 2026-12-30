#include "PluginEditor.h"
#include "BinaryData.h"

#define utf(s) juce::String::fromUTF8 (s)

namespace col
{
    const juce::Colour back (0xff0a0a0b), card (0xff151517), field (0xff232327), selected (0xff4a4a53),
                       line (0xff1d1d20), grid (0xff1b1b1f), border (0xff3a3a41),
                       text (0xffededf0), soft (0xffb9b9c0), dim (0xffa2a2aa), faint (0xff8b8b94),
                       accent (0xff6f8cff), idle (0xff6d6d76), warn (0xfff0c05a);
    const juce::Colour seats[] = { juce::Colour (0xfff0c05a), juce::Colour (0xff5fd0a5), juce::Colour (0xffe0846f), juce::Colour (0xffb58cf5),
                                   juce::Colour (0xff6fc3e8), juce::Colour (0xffd6d17a), juce::Colour (0xffe58fb8), juce::Colour (0xffa9b4c4) };
}

//==============================================================================
Theme::Theme()
{
    auto load = [] (const char* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); };
    regular   = load (BinaryData::GeistRegular_ttf,  BinaryData::GeistRegular_ttfSize);
    medium    = load (BinaryData::GeistMedium_ttf,   BinaryData::GeistMedium_ttfSize);
    semibold  = load (BinaryData::GeistSemiBold_ttf, BinaryData::GeistSemiBold_ttfSize);
    serifFace = load (BinaryData::SourceSerif4SubheadRegular_ttf, BinaryData::SourceSerif4SubheadRegular_ttfSize);

    crown = juce::Drawable::parseSVGPath ("M37.67 10.80A19 19 0 1 0 43 24L42.00 24.00A16.7 16.7 0 1 1 36.90 11.99Z");
    wave  = juce::Drawable::parseSVGPath ("M5 24C11 24 12.5 13 18.5 13C25 13 24.5 33 31 33C37 33 37 24 43 24");

    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::highlightColourId, col::accent.withAlpha (0.45f));
    setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
    setColour (juce::CaretComponent::caretColourId, col::accent);
    setColour (juce::TooltipWindow::backgroundColourId, col::field);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::TooltipWindow::outlineColourId, col::border);
}

juce::Font Theme::sans (float px, int weight) const
{
    return juce::Font (juce::FontOptions (weight >= 600 ? semibold : weight >= 500 ? medium : regular).withPointHeight (px));
}

juce::Font Theme::serif (float px) const
{
    return juce::Font (juce::FontOptions (serifFace).withPointHeight (px).withKerningFactor (-0.02f));
}

void Theme::drawLogo (juce::Graphics& g, juce::Rectangle<float> r, float stroke) const
{
    const auto t = juce::AffineTransform::scale (r.getWidth() / 48.0f).translated (r.getX(), r.getY());
    g.fillPath (crown, t);
    juce::Path p (wave);
    p.applyTransform (t);
    g.strokePath (p, juce::PathStrokeType (stroke * r.getWidth() / 48.0f));
}

void Theme::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 4.0f);
    if (e.hasKeyboardFocus (true) && ! e.isReadOnly())
    {
        g.setColour (col::border);
        g.fillRect (0, h - 1, w, 1);
    }
}

void PaintButton::paintButton (juce::Graphics& g, bool, bool)
{
    painter (g, *this);
    if (hasKeyboardFocus (false))
    {
        g.setColour (col::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f, 1.5f);
    }
}

//==============================================================================
namespace
{
    constexpr double fMin = 20.0, fMax = 20000.0;
    float xForFrequency (double f, float width)  { return width * (float) (std::log (f / fMin) / std::log (fMax / fMin)); }
}

void Spectrum::advance (bool isLive)
{
    live = isLive;
    int s1, n1, s2, n2;
    proc.scopeFifo.prepareToRead (proc.scopeFifo.getNumReady(), s1, n1, s2, n2);
    const int n = n1 + n2;
    auto add = [this] (int start, int count)
    {
        const int c = juce::jmin (count, size);
        std::move (history.begin() + c, history.end(), history.begin());
        std::copy_n (proc.scopeData.begin() + start + count - c, c, history.end() - c);
    };
    if (n1 > 0) add (s1, n1);
    if (n2 > 0) add (s2, n2);
    proc.scopeFifo.finishedRead (n);

    std::array<float, points> target {};
    if (n > 0)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        std::copy (history.begin(), history.end(), work.begin());
        window.multiplyWithWindowingTable (work.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);

        const double rate = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        const double step = std::pow (fMax / fMin, 1.0 / (points - 1));
        for (int i = 0; i < points; ++i)
        {
            const double f = fMin * std::pow (step, i);
            const double lo = f / std::sqrt (step) * size / rate, hi = f * std::sqrt (step) * size / rate;
            float mag = 0;
            if (hi - lo < 1.5) // graves: interpola entre as raias
            {
                const double b = f * size / rate;
                const int k = juce::jlimit (0, size / 2 - 1, (int) b);
                mag = juce::jmap ((float) (b - k), work[(size_t) k], work[(size_t) k + 1]);
            }
            else
                for (int k = (int) lo; k <= juce::jmin ((int) hi, size / 2); ++k)
                    mag = juce::jmax (mag, work[(size_t) k]);

            // Inclinacao de 3 dB por oitava: uma mix equilibrada fica quase plana.
            const float db = juce::Decibels::gainToDecibels (mag * 4.0f / (float) size, -120.0f)
                           + 3.0f * (float) std::log2 (f / 1000.0) + proc.sendGain->get();
            target[(size_t) i] = juce::jlimit (0.0f, 1.0f, (db + 72.0f) / 72.0f);
        }
    }
    for (size_t i = 0; i < points; ++i)
    {
        level[i] += (target[i] - level[i]) * (target[i] > level[i] ? 0.55f : 0.16f);
        peak[i] = juce::jmax (level[i], peak[i] - 0.004f);
    }
    repaint();
}

void Spectrum::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float w = r.getWidth(), h = r.getHeight();
    static const std::pair<double, const char*> marks[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                             { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } };
    g.setColour (col::grid);
    for (auto& m : marks)      g.fillRect (xForFrequency (m.first, w), 0.0f, 1.0f, h);
    for (int i = 1; i < 4; ++i) g.fillRect (0.0f, h * (float) i / 4.0f, w, 1.0f);

    auto curve = [&] (const std::array<float, points>& a)
    {
        auto pt = [&] (int i)
        {
            // Media com os vizinhos para a linha sair suave.
            const auto v = 0.25f * a[(size_t) juce::jmax (0, i - 1)] + 0.5f * a[(size_t) i] + 0.25f * a[(size_t) juce::jmin (points - 1, i + 1)];
            return juce::Point<float> (w * (float) i / (points - 1), h - 1.0f - v * (h - 30.0f));
        };
        juce::Path p;
        p.startNewSubPath (pt (0));
        for (int i = 1; i < points - 1; ++i)
            p.quadraticTo (pt (i), (pt (i) + pt (i + 1)) * 0.5f);
        p.lineTo (pt (points - 1));
        return p;
    };
    auto closed = [&] (juce::Path p) { p.lineTo (w, h); p.lineTo (0, h); p.closeSubPath(); return p; };

    g.setColour (col::field);
    g.fillPath (closed (curve (peak)));
    const auto c = live ? col::accent : col::idle;
    const auto line = curve (level);
    g.setGradientFill (juce::ColourGradient::vertical (c.withAlpha (0.46f), 0.0f, c.withAlpha (0.05f), h));
    g.fillPath (closed (line));
    g.setColour (c);
    g.strokePath (line, juce::PathStrokeType (1.6f));

    auto& theme = dynamic_cast<Theme&> (getLookAndFeel());
    g.setFont (theme.sans (11.0f));
    g.setColour (col::faint);
    for (auto& m : marks)
        g.drawText (m.second, juce::Rectangle<float> (xForFrequency (m.first, w) + 6.0f, 9.0f, 40.0f, 16.0f), juce::Justification::centredLeft);
}

//==============================================================================
Knob::Knob (Theme& t) : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox), theme (t)
{
    setDoubleClickReturnValue (true, 0.0);
    setMouseDragSensitivity (180);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setTitle ("Volume do envio");
    setTooltip (utf ("Muda só o volume de quem ouve. Dois cliques voltam para 0 dB."));
}

void Knob::paint (juce::Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float a0 = juce::degreesToRadians (-135.0f), a1 = juce::degreesToRadians (135.0f);
    const float now = a0 + (a1 - a0) * (float) valueToProportionOfLength (getValue());
    for (int i = 0; i <= 18; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 18.0f;
        g.setColour (a <= now + 0.01f ? col::soft : juce::Colour (0xff4b4b54));
        g.drawLine ({ c.getPointOnCircumference (18.0f, a), c.getPointOnCircumference (23.0f, a) }, 1.0f);
    }
    g.setColour (col::card);
    g.fillEllipse (juce::Rectangle<float> (30, 30).withCentre (c));
    g.setColour (juce::Colour (0xffd8d8dd));
    g.drawEllipse (juce::Rectangle<float> (30, 30).withCentre (c), 1.4f);
    g.setColour (juce::Colours::white);
    g.drawLine ({ c.getPointOnCircumference (5.5f, now), c.getPointOnCircumference (13.0f, now) }, 2.0f);
}

//==============================================================================
// Painel que abre ao clicar na marca.
class Panel : public juce::Component
{
public:
    explicit Panel (MainView& v) : view (v),
        close ("Fechar", [] (juce::Graphics& g, PaintButton&)
        {
            g.setColour (col::soft);
            g.drawLine (16, 16, 28, 28, 1.6f);
            g.drawLine (28, 16, 16, 28, 1.6f);
        }),
        renew ("Novo link", outlined), server ("Trocar servidor", outlined)
    {
        close.onClick = [this] { view.setAboutOpen (false); };
        renew.setTooltip (utf ("Cria outro link. O antigo para de funcionar."));
        renew.onClick = [this]
        {
            const bool wasRunning = view.proc.engine.isRunning();
            view.proc.engine.stop();
            view.proc.renewKey();
            if (wasRunning) view.proc.share();
            view.refresh();
            view.setAboutOpen (false);
        };
        server.onClick = [this]
        {
            view.proc.engine.stop();
            view.choosingServer = true;
            view.refresh();
            view.setAboutOpen (false);
        };
        for (auto* b : { &close, &renew, &server }) addAndMakeVisible (b);
    }

    void paint (juce::Graphics& g) override
    {
        auto& t = view.theme;
        g.fillAll (juce::Colour (0xb8050506));
        const auto b = box().toFloat();
        g.setColour (col::card);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (juce::Colour (0xff34343a));
        g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

        g.setColour (col::text);
        t.drawLogo (g, juce::Rectangle<float> (88, 88).withCentre ({ b.getCentreX(), b.getY() + 76.0f }), 1.3f);
        g.setFont (t.serif (26.0f));
        g.drawText (APP_BRAND, juce::Rectangle<float> (b.getX(), b.getY() + 122.0f, b.getWidth(), 36.0f), juce::Justification::centred);

        const std::pair<const char*, juce::String> rows[] = {
            { "Plugin", APP_NAME }, { "Versão", APP_VERSION },
            { "Formato", juce::String (juce::AudioProcessor::getWrapperTypeDescription (view.proc.wrapperType)) + ", 64 bits" },
            { "Licença", utf ("AGPLv3, código aberto") }, { "Feito com", "JUCE, WebRTC e Opus" } };
        float y = b.getY() + 176.0f;
        for (auto& r : rows)
        {
            g.setFont (t.sans (14.0f));
            g.setColour (col::dim);
            g.drawText (utf (r.first), juce::Rectangle<float> (b.getX() + 32.0f, y, 84.0f, 20.0f), juce::Justification::centredLeft);
            g.setColour (col::text);
            g.drawText (r.second, juce::Rectangle<float> (b.getX() + 116.0f, y, 220.0f, 20.0f), juce::Justification::centredLeft);
            y += 26.0f;
        }
    }
    void resized() override
    {
        const auto b = box();
        close.setBounds (b.getRight() - 50, b.getY() + 6, 44, 44);
        auto row = b.reduced (32, 26).removeFromBottom (40);
        renew.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
        server.setBounds (row.withTrimmedLeft (8));
    }
    void mouseDown (const juce::MouseEvent& e) override  { if (! box().contains (e.getPosition())) view.setAboutOpen (false); }

private:
    static void outlined (juce::Graphics& g, PaintButton& b)
    {
        g.setColour (b.isOver() ? col::selected : col::field);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 4.0f);
        g.setColour (col::text);
        g.setFont (dynamic_cast<Theme&> (b.getLookAndFeel()).sans (14.0f, 500));
        g.drawText (b.getName(), b.getLocalBounds(), juce::Justification::centred);
    }
    juce::Rectangle<int> box() const  { return juce::Rectangle<int> (360, 390).withCentre (getLocalBounds().getCentre()); }
    MainView& view;
    PaintButton close, renew, server;
};

//==============================================================================
MainView::MainView (AppProcessor& p) : proc (p),
    toggle ("Compartilhar", [this] (juce::Graphics& g, PaintButton& b)
    {
        const bool live = proc.engine.isRunning();
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff121214));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (live ? col::accent : col::border);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.fillRoundedRectangle (13, 12, 42, 24, 12.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (live ? 34.0f : 16.0f, 15.0f, 18.0f, 18.0f);
        g.setColour (col::text);
        g.setFont (theme.sans (15.0f, 500));
        g.drawText (statusText, juce::Rectangle<float> (69, 0, r.getWidth() - 74, r.getHeight()), juce::Justification::centredLeft);
    }),
    copy ("Copiar link", [this] (juce::Graphics& g, PaintButton& b)
    {
        g.setColour (b.isOver() ? juce::Colours::white : col::text);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 4.0f);
        g.setColour (col::back);
        g.setFont (theme.sans (14.0f, 600));
        g.drawText (editingServer() ? "Salvar" : copiedTicks > 0 ? "Copiado" : "Copiar", b.getLocalBounds(), juce::Justification::centred);
    }),
    brand ("Sobre o plugin", [this] (juce::Graphics& g, PaintButton&)
    {
        g.setColour (col::text);
        theme.drawLogo (g, { 12, 8, 28, 28 }, 1.9f);
        g.setFont (theme.serif (20.0f));
        g.drawText (APP_BRAND, 50, 0, 60, 42, juce::Justification::centredLeft);
    }),
    gainAttachment (*p.sendGain, knob, nullptr), spectrum (p)
{
    setLookAndFeel (&theme);

    titleBox.setFont (theme.serif (27.0f));
    titleBox.setTextToShowWhenEmpty (utf ("nome da faixa"), col::faint);
    titleBox.setText (proc.getTitle(), false);
    titleBox.onTextChange = [this] { proc.setTitle (titleBox.getText()); };
    artistBox.setFont (theme.sans (14.0f));
    artistBox.setColour (juce::TextEditor::textColourId, col::dim);
    artistBox.setTextToShowWhenEmpty (utf ("seu nome"), col::faint);
    artistBox.setText (proc.getArtist(), false);
    artistBox.onTextChange = [this] { proc.setArtist (artistBox.getText()); };
    for (auto* b : { &titleBox, &artistBox })
    {
        b->setInputRestrictions (80);
        b->setIndents (4, 0);
        b->setJustification (juce::Justification::centredLeft);
        b->onReturnKey = b->onEscapeKey = [b] { b->giveAwayKeyboardFocus(); };
        addAndMakeVisible (b);
    }
    titleBox.setTitle (utf ("Nome da faixa, aparece no site"));
    artistBox.setTitle (utf ("Seu nome, aparece no site"));

    linkBox.setFont (theme.sans (14.0f));
    linkBox.setColour (juce::TextEditor::backgroundColourId, col::field);
    linkBox.setIndents (12, 0);
    linkBox.setJustification (juce::Justification::centredLeft);
    linkBox.setTextToShowWhenEmpty (utf ("cole aqui o endereço do servidor"), col::dim);
    linkBox.onReturnKey = [this] { if (! linkBox.isReadOnly()) saveServer(); };
    addAndMakeVisible (linkBox);

    toggle.onClick = [this]
    {
        if (proc.engine.isRunning())              proc.engine.stop();
        else if (editingServer())                 linkBox.grabKeyboardFocus();
        else                                      proc.share();
        refresh();
    };
    copy.onClick = [this]
    {
        if (editingServer()) { saveServer(); return; }
        juce::SystemClipboard::copyTextToClipboard (proc.getShareLink());
        copiedTicks = 45;
        copy.repaint();
    };
    brand.onClick = [this] { setAboutOpen (true); };
    for (auto* b : { &toggle, &copy, &brand }) addAndMakeVisible (b);

    for (int k : { 128, 256, 320, 510 })
    {
        rates.push_back (std::make_unique<PaintButton> (juce::String (k) + " kbps", [this, k] (juce::Graphics& g, PaintButton& b)
        {
            const bool on = proc.getBitrateKbps() == k;
            if (on)
            {
                g.setColour (col::selected);
                g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 4.0f);
            }
            g.setColour (on ? juce::Colours::white : juce::Colour (0xffb0b0b8));
            g.setFont (theme.sans (14.0f, 500));
            g.drawText (juce::String (k), b.getLocalBounds(), juce::Justification::centred);
        }));
        rates.back()->onClick = [this, k] { proc.setBitrateKbps (k); for (auto& r : rates) r->repaint(); };
        addAndMakeVisible (*rates.back());
    }

    knob.onValueChange = [this] { repaint (640, 20, 180, 52); };
    addAndMakeVisible (knob);
    addAndMakeVisible (spectrum);
    setSize (width, height);
    refresh();
    startTimerHz (30);
}

MainView::~MainView()  { panel.reset(); setLookAndFeel (nullptr); }

void MainView::saveServer()
{
    // Em branco volta para o servidor que veio no plugin, se houver.
    if (linkBox.getText().trim().isEmpty() && juce::String (APP_SERVER).isEmpty()) return;
    proc.setServerUrl (linkBox.getText());
    choosingServer = false;
    linkBox.giveAwayKeyboardFocus();
    refresh();
}

void MainView::setAboutOpen (bool open)
{
    if (! open)
    {
        // O clique que fecha vem de um botao do proprio painel.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainView> (this)] { if (safe) safe->panel.reset(); });
        return;
    }
    panel = std::make_unique<Panel> (*this);
    addAndMakeVisible (*panel);
    panel->setBounds (getLocalBounds());
}

void MainView::refresh()
{
    using S = StreamEngine::Status;
    juce::String s, n;
    switch (proc.engine.getStatus())
    {
        case S::stopped:     s = "Compartilhar"; break;
        case S::connecting:  s = "Conectando"; break;
        case S::online:      s = "No ar"; break;
        case S::serverError: s = "Reconectando"; n = utf ("servidor: ") + proc.engine.getErrorDetail(); break;
        case S::replaced:    s = "Compartilhar"; n = utf ("aberto em outra cópia do plugin"); break;
    }
    if (proc.getServerUrl().isEmpty()) n = utf ("falta o servidor");
    else if (choosingServer)           n = juce::String (APP_SERVER).isEmpty() ? "novo servidor" : utf ("vazio volta ao padrão");
    if (s != statusText || n != notice)
    {
        statusText = s;
        notice = n;
        repaint();
    }

    const auto link = proc.getShareLink();
    const bool editable = editingServer();
    if (linkBox.isReadOnly() == editable)
    {
        linkBox.setReadOnly (! editable);
        linkBox.setText ({}, false);
        linkBox.setSelectAllWhenFocused (! editable);
    }
    const auto shown = link.fromFirstOccurrenceOf ("://", false, false);
    if (! editable && linkBox.getText() != shown)
    {
        linkBox.setText (shown, false);
        linkBox.setCaretPosition (0);
    }
    if (shownListeners != proc.engine.getNumListeners())
    {
        shownListeners = proc.engine.getNumListeners();
        repaint();
    }
    // O projeto da DAW pode carregar outro nome com a janela aberta.
    if (! titleBox.hasKeyboardFocus (true) && titleBox.getText() != proc.getTitle())
        titleBox.setText (proc.getTitle(), false);
}

void MainView::timerCallback()
{
    spectrum.advance (proc.engine.isRunning());
    if (copiedTicks > 0 && --copiedTicks == 0) copy.repaint();
    if (++ticks % 10 == 0) { refresh(); toggle.repaint(); }
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (col::back);
    g.setColour (col::line);
    g.fillRect (0, 91, width, 1);
    g.fillRect (0, 430, width, 1);

    g.setColour (col::dim);
    g.setFont (theme.sans (12.0f, 500));
    g.drawText ("Envio", 640, 29, 168, 16, juce::Justification::centredRight);
    g.setColour (col::text);
    g.setFont (theme.sans (14.0f, 500));
    const double db = std::abs (knob.getValue()) < 0.05 ? 0.0 : knob.getValue();
    g.drawText ((db > 0 ? "+" : "") + juce::String (db, 1).replaceCharacter ('.', ',') + " dB", 640, 45, 168, 18, juce::Justification::centredRight);

    const auto card = [&] (int x, int w, const juce::String& left, const juce::String& right, juce::Colour rc)
    {
        g.setColour (col::card);
        g.fillRoundedRectangle ((float) x, 442.0f, (float) w, 106.0f, 6.0f);
        g.setFont (theme.sans (13.0f, 500));
        g.setColour (col::soft);
        g.drawText (left, x + 14, 454, w - 28, 20, juce::Justification::centredLeft);
        g.setColour (rc);
        g.drawText (right, x + 14, 454, w - 28, 20, juce::Justification::centredRight);
    };
    const int n = proc.engine.getNumListeners();
    card (12, 344, "Link", notice, col::warn);
    card (364, 287, "Qualidade", "kbps", col::soft);
    card (659, 229, "Ouvindo", juce::String (n) + " de 8", col::soft);

    g.setColour (col::field);
    g.fillRoundedRectangle (378, 490, 259, 44, 4.0f);
    for (int i = 0; i < 8; ++i)
    {
        const juce::Rectangle<float> dot (673.0f + 25.86f * (float) i, 502.0f, 20.0f, 20.0f);
        if (i < n) { g.setColour (col::seats[i]); g.fillEllipse (dot); }
        else       { g.setColour (juce::Colour (0xff4b4b54)); g.drawEllipse (dot.reduced (0.75f), 1.5f); }
    }

    g.setColour (col::text);
    g.setFont (theme.serif (20.0f));
    g.drawText (APP_NAME, 676, 560, 200, 42, juce::Justification::centredRight);
}

void MainView::resized()
{
    titleBox.setBounds (20, 14, 310, 38);
    artistBox.setBounds (20, 52, 310, 22);
    toggle.setBounds (354, 22, 192, 48);
    knob.setBounds (820, 18, 56, 56);
    spectrum.setBounds (0, 92, width, 338);
    linkBox.setBounds (26, 490, 226, 44);
    copy.setBounds (258, 490, 84, 44);
    for (int i = 0; i < 4; ++i)
        rates[(size_t) i]->setBounds (378 + i * 259 / 4, 490, 65, 44);
    brand.setBounds (12, 560, 100, 44);
    if (panel) panel->setBounds (getLocalBounds());
}

//==============================================================================
AppEditor::AppEditor (AppProcessor& p) : AudioProcessorEditor (p), view (p), proc (p)
{
    addAndMakeVisible (view);
    const float s = p.getUiScale();
    setResizable (true, true);
    setResizeLimits (MainView::width * 6 / 10, MainView::height * 6 / 10, MainView::width * 2, MainView::height * 2);
    getConstrainer()->setFixedAspectRatio ((double) MainView::width / MainView::height);
    setSize (juce::roundToInt (MainView::width * s), juce::roundToInt (MainView::height * s));
}

void AppEditor::resized()
{
    const float s = (float) getWidth() / MainView::width;
    view.setTransform (juce::AffineTransform::scale (s));
    view.setBounds (0, 0, MainView::width, MainView::height);
    proc.setUiScale (s);
}
