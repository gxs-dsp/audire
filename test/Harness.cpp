// Roda o plugin sem DAW: toca 440 Hz na esquerda e 1000 Hz na direita.
// Uso: PluginTeste <servidor> <segundos> [taxa] [bloco] [pausaInicio pausaFim] [foto.png]
#include "PluginEditor.h"
#include <iostream>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct FakeHead : juce::AudioPlayHead
{
    double t = 72.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (140.0);
        i.setTimeInSeconds (t);
        i.setIsPlaying (true);
        return i;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray a (argv + 1, argc - 1);
    const double seconds = a[1].getDoubleValue();
    const double rate = a[2].isEmpty() ? 48000.0 : a[2].getDoubleValue();
    const int block = a[3].isEmpty() ? 512 : a[3].getIntValue();
    const double gapA = a[4].getDoubleValue(), gapB = a[5].getDoubleValue();

    std::unique_ptr<AppProcessor> p (dynamic_cast<AppProcessor*> (createPluginFilter()));
    p->setServerUrl (a[0]);
    p->setRateAndBufferSizeDetails (rate, block);
    p->prepareToPlay (rate, block);
    FakeHead head;
    p->setPlayHead (&head);
    p->setTitle (juce::String::fromUTF8 ("refrão novo v3"));
    p->setArtist ("GXS <b>teste</b>");
    if (juce::SystemStats::getEnvironmentVariable ("GANHO", {}).isNotEmpty())
        *p->sendGain = juce::SystemStats::getEnvironmentVariable ("GANHO", {}).getFloatValue();
    p->share();
    auto editor = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditor());
    juce::Random rnd (1);
    const bool noise = a[6].isNotEmpty() && a[7] == "ruido";
    std::cout << "LINK " << p->getShareLink() << std::endl;

    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    double phase[2] {};
    const double freq[2] { 440.0, 1000.0 };
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    int last = -1;
    for (juce::int64 n = 0;; n += block)
    {
        const double t = (double) n / rate;
        if (t > seconds) break;
        while (juce::Time::getMillisecondCounterHiRes() - t0 < t * 1000.0)
            juce::Thread::sleep (1);
        if (t >= gapA && t < gapB) continue; // DAW parada: nao chama o plugin

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
            {
                buf.setSample (ch, i, 0.5f * (float) std::sin (phase[ch]));
                phase[ch] += juce::MathConstants<double>::twoPi * freq[ch] / rate;
            }
        if (noise) // ruido rosa simples, para ver o espectro cheio
            for (int i = 0; i < block; ++i)
            {
                static float z[3] {};
                const float x = rnd.nextFloat() * 2.0f - 1.0f;
                z[0] = 0.99765f * z[0] + x * 0.099046f; z[1] = 0.963f * z[1] + x * 0.2965164f; z[2] = 0.57f * z[2] + x * 1.0526913f;
                buf.setSample (0, i, 0.06f * (z[0] + z[1] + z[2] + x * 0.1848f)); buf.setSample (1, i, buf.getSample (0, i));
            }
        head.t = 72.0 + t;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        juce::AudioBuffer<float> before (buf);
        p->processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            if (std::memcmp (before.getReadPointer (ch), buf.getReadPointer (ch), sizeof (float) * (size_t) block) != 0)
                { std::cout << "ERRO audio alterado" << std::endl; return 1; }

        if ((int) t != last)
        {
            last = (int) t;
            std::cout << "t=" << last << " status=" << (int) p->engine.getStatus()
                      << " ouvintes=" << p->engine.getNumListeners() << std::endl;
        }
    }

    if (a[6].isNotEmpty())
    {
        auto shot = [&] (juce::String name)
        {
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
            juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (name);
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        shot (a[6]);
        dynamic_cast<AppEditor*> (editor.get())->view.setAboutOpen (true);
        shot ("painel.png");
    }
    {
        // Dois cliques no knob voltam para 0 dB.
        *p->sendGain = 3.0f;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        for (auto* c : dynamic_cast<AppEditor*> (editor.get())->view.getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
            {
                const auto now = juce::Time::getCurrentTime();
                const auto mid = k->getLocalBounds().getCentre().toFloat();
                const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), mid, juce::ModifierKeys::leftButtonModifier,
                                          0.0f, 0.0f, 0.0f, 0.0f, 0.0f, k, k, now, mid, now, 2, false);
                std::cout << "KNOB antes " << k->getValue();
                k->mouseDoubleClick (e);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                std::cout << " depois " << k->getValue() << " parametro " << p->sendGain->get() << std::endl;
            }
        p->engine.stop();
        p->setServerUrl ({});
        p->setTitle ({});
        p->setArtist ({});
        editor.reset (p->createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile ("vazio.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), os);
        p->setTitle ("x");
        *p->sendGain = -6.0f;
    }
    editor.reset();
    juce::MemoryBlock state;
    p->getStateInformation (state);
    {
        AppProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        std::cout << "ESTADO " << other.getTitle() << " " << other.sendGain->get() << std::endl;
    }
    const double s0 = juce::Time::getMillisecondCounterHiRes();
    p.reset();
    std::cout << "FIM fechou em " << (int) (juce::Time::getMillisecondCounterHiRes() - s0) << " ms" << std::endl;
}
