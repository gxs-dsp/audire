#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "StreamEngine.h"

class AppProcessor : public juce::AudioProcessor,
                     private juce::AudioProcessorParameter::Listener
{
public:
    AppProcessor();
    ~AppProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }
    const juce::String getName() const override              { return APP_NAME; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0.0; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // O projeto guarda o nome da faixa e o volume de envio. A transmissao nunca
    // liga sozinha ao abrir uma sessao.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Preferencias deste computador
    juce::String getServerUrl();
    void setServerUrl (const juce::String&);
    int  getBitrateKbps();
    void setBitrateKbps (int);
    juce::String getArtist();
    void setArtist (const juce::String&);
    juce::String getKey();
    void renewKey();
    juce::String getShareLink();
    float getUiScale();
    void setUiScale (float);

    juce::String getTitle() const;
    void setTitle (const juce::String&);

    void share();

    StreamEngine engine;
    juce::AudioParameterFloat* sendGain = nullptr;   // dB

    // Copia em mono para o desenho do espectro. Se a janela esta fechada, a
    // fila enche e nada mais e copiado.
    juce::AbstractFifo scopeFifo { 1 << 15 };
    std::vector<float> scopeData = std::vector<float> (1 << 15);

private:
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void updateInfo();

    std::unique_ptr<juce::PropertiesFile> settings;
    juce::CriticalSection titleLock;
    juce::String title;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AppProcessor)
};
