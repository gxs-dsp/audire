#include "PluginProcessor.h"
#include "PluginEditor.h"

AppProcessor::AppProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    addParameter (sendGain = new juce::AudioParameterFloat (
        juce::ParameterID { "envio", 1 }, "Envio", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    sendGain->addListener (this);

    juce::PropertiesFile::Options o;
    o.applicationName = APP_NAME;
    o.filenameSuffix = ".settings";
    o.folderName = APP_BRAND;
    o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
    engine.setBitrate (getBitrateKbps() * 1000);
    updateInfo();
}

AppProcessor::~AppProcessor()  { sendGain->removeListener (this); }

void AppProcessor::parameterValueChanged (int, float)
{
    engine.setGain (juce::Decibels::decibelsToGain (sendGain->get()));
}

bool AppProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void AppProcessor::prepareToPlay (double sampleRate, int blockSize)  { engine.prepare (sampleRate, blockSize); }

void AppProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // O audio passa intacto; aqui so fazemos copias.
    const int channels = juce::jmin (2, getMainBusNumInputChannels(), buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    if (channels < 1 || isNonRealtime()) // durante um bounce o audio nao corre em tempo real
        return;

    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            engine.bpm = pos->getBpm().orFallback (0.0);
            engine.songSeconds = pos->getTimeInSeconds().orFallback (0.0);
            engine.playing = pos->getIsPlaying();
        }

    engine.push (buffer, channels);

    if (scopeFifo.getFreeSpace() >= n)
    {
        const float* l = buffer.getReadPointer (0);
        const float* r = buffer.getReadPointer (channels - 1);
        int s1, n1, s2, n2;
        scopeFifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) scopeData[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
        for (int i = 0; i < n2; ++i) scopeData[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
        scopeFifo.finishedWrite (n1 + n2);
    }
}

juce::AudioProcessorEditor* AppProcessor::createEditor()  { return new AppEditor (*this); }

void AppProcessor::getStateInformation (juce::MemoryBlock& block)
{
    juce::XmlElement xml ("estado");
    xml.setAttribute ("faixa", getTitle());
    xml.setAttribute ("envio", (double) sendGain->get());
    copyXmlToBinary (xml, block);
}

void AppProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        setTitle (xml->getStringAttribute ("faixa"));
        *sendGain = (float) xml->getDoubleAttribute ("envio", 0.0);
    }
}

juce::String AppProcessor::getTitle() const
{
    const juce::ScopedLock g (titleLock);
    return title;
}

void AppProcessor::setTitle (const juce::String& t)
{
    {
        const juce::ScopedLock g (titleLock);
        title = t.substring (0, 80);
    }
    updateInfo();
}

void AppProcessor::updateInfo()                        { engine.setInfo (getTitle(), getArtist()); }

juce::String AppProcessor::getArtist()                 { return settings->getValue ("artist"); }
void AppProcessor::setArtist (const juce::String& a)
{
    settings->setValue ("artist", a.trim().substring (0, 80));
    settings->saveIfNeeded();
    updateInfo();
}

juce::String AppProcessor::getServerUrl()              
{
    const auto own = settings->getValue ("server");
    return own.isNotEmpty() ? own : StreamEngine::normaliseServerUrl (APP_SERVER);
}
void AppProcessor::setServerUrl (const juce::String& u)
{
    settings->setValue ("server", StreamEngine::normaliseServerUrl (u));
    settings->saveIfNeeded();
}

int  AppProcessor::getBitrateKbps()                    { return settings->getIntValue ("kbps", 256); }
void AppProcessor::setBitrateKbps (int k)
{
    settings->setValue ("kbps", k);
    settings->saveIfNeeded();
    engine.setBitrate (k * 1000);
}

float AppProcessor::getUiScale()                       { return juce::jlimit (0.6f, 2.0f, (float) settings->getDoubleValue ("scale", 1.0)); }
void AppProcessor::setUiScale (float s)                { settings->setValue ("scale", (double) s); }

juce::String AppProcessor::getKey()
{
    settings->reload(); // outra copia do plugin pode ter trocado o link
    if (settings->getValue ("key").length() < 32)
        renewKey();
    return settings->getValue ("key");
}

void AppProcessor::renewKey()
{
    settings->setValue ("key", StreamEngine::createSecretKey());
    settings->saveIfNeeded();
}

juce::String AppProcessor::getShareLink()
{
    const auto s = getServerUrl();
    return s.isEmpty() ? juce::String() : s + "/#" + StreamEngine::roomFromKey (getKey());
}

void AppProcessor::share()
{
    if (getServerUrl().isNotEmpty())
        engine.start (getServerUrl(), getKey());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()  { return new AppProcessor(); }
