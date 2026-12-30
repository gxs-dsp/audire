#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

struct Theme : juce::LookAndFeel_V4
{
    Theme();
    juce::Font sans (float px, int weight = 400) const;
    juce::Font serif (float px) const;
    juce::Typeface::Ptr regular, medium, semibold, serifFace;
    juce::Path crown, wave;                          // a logo, numa grade de 48
    void drawLogo (juce::Graphics&, juce::Rectangle<float>, float stroke) const;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override {}
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
};

// Botao desenhado por uma funcao, com foco de teclado visivel.
struct PaintButton : juce::Button
{
    PaintButton (const juce::String& name, std::function<void (juce::Graphics&, PaintButton&)> p)
        : juce::Button (name), painter (std::move (p)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool, bool) override;
    std::function<void (juce::Graphics&, PaintButton&)> painter;
};

class Spectrum : public juce::Component
{
public:
    explicit Spectrum (AppProcessor& p) : proc (p) {}
    void advance (bool live);
    void paint (juce::Graphics&) override;
    static constexpr int points = 151;
private:
    AppProcessor& proc;
    bool live = false;
    static constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> history = std::vector<float> ((size_t) size), work = std::vector<float> ((size_t) size * 2);
    std::array<float, points> level {}, peak {};
};

class Knob : public juce::Slider
{
public:
    explicit Knob (Theme&);
    void paint (juce::Graphics&) override;
private:
    Theme& theme;
};

class Panel;

class MainView : public juce::Component, private juce::Timer
{
public:
    explicit MainView (AppProcessor&);
    ~MainView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setAboutOpen (bool);
    static constexpr int width = 900, height = 604;
private:
    void timerCallback() override;
    void refresh();
    void saveServer();

    AppProcessor& proc;
    Theme theme;
    juce::TextEditor titleBox, artistBox, linkBox;
    PaintButton toggle, copy, brand;
    std::vector<std::unique_ptr<PaintButton>> rates;
    Knob knob { theme };
    juce::SliderParameterAttachment gainAttachment;
    Spectrum spectrum;
    std::unique_ptr<Panel> panel;
    int copiedTicks = 0, ticks = 0, shownListeners = -1;
    bool choosingServer = false;
    bool editingServer()  { return choosingServer || proc.getServerUrl().isEmpty(); }
    juce::String statusText, notice;
    friend class Panel;
};

class AppEditor : public juce::AudioProcessorEditor
{
public:
    explicit AppEditor (AppProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override  { g.fillAll (juce::Colour (0xff0a0a0b)); }
    MainView view;
private:
    AppProcessor& proc;
    juce::TooltipWindow tooltips { this, 600 };
};
