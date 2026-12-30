#include "StreamEngine.h"
#include <juce_cryptography/juce_cryptography.h>
#include <opus.h>
#include <rtc/rtc.hpp>
#include <random>

namespace
{
    std::atomic<int> engineCount { 0 };

    juce::String randomHex (int bytes)
    {
        std::random_device rd;
        juce::String s;
        for (int i = 0; i < bytes; ++i)
            s << juce::String::toHexString ((int) (rd() & 0xff)).paddedLeft ('0', 2);
        return s;
    }

    juce::var makeObject (std::initializer_list<std::pair<const char*, juce::var>> items)
    {
        auto* o = new juce::DynamicObject();
        for (auto& i : items)
            o->setProperty (i.first, i.second);
        return juce::var (o);
    }
}

//==============================================================================
// Os callbacks do WebRTC chegam em outras threads e guardam so um weak_ptr do
// Peer: nunca apontam para o plugin, que pode ser fechado a qualquer momento.
struct StreamEngine::Peer
{
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::Track> track;
    std::shared_ptr<rtc::DataChannel> data;
    std::shared_ptr<rtc::RtpPacketizationConfig> rtp;

    std::mutex lock;
    juce::String offer;                       // pronta quando nao vazia
    std::atomic<bool> connected { false }, dead { false };
    bool offerDelivered = false, answerApplied = false;
    juce::uint32 createdAt = juce::Time::getMillisecondCounter();

    ~Peer()
    {
        if (data != nullptr) data->resetCallbacks();
        if (pc != nullptr)
        {
            pc->resetCallbacks();
            pc->close();
        }
    }
};

//==============================================================================
StreamEngine::StreamEngine()
{
    ++engineCount;
    int err = 0;
    encoder = opus_encoder_create (opusRate, 2, OPUS_APPLICATION_AUDIO, &err);
    jassert (err == OPUS_OK);
    opus_encoder_ctl (encoder, OPUS_SET_SIGNAL (OPUS_SIGNAL_MUSIC));
    opus_encoder_ctl (encoder, OPUS_SET_COMPLEXITY (10));
}

StreamEngine::~StreamEngine()
{
    stop();
    opus_encoder_destroy (encoder);

    // Ao sair a ultima instancia, encerra as threads do WebRTC antes que a DAW
    // descarregue o plugin da memoria.
    if (--engineCount == 0)
        rtc::Cleanup().wait_for (std::chrono::seconds (5));
}

juce::String StreamEngine::createSecretKey()  { return randomHex (32); }

juce::String StreamEngine::roomFromKey (const juce::String& k)
{
    // O link traz so este resumo; sem a chave, ninguem transmite no seu lugar.
    return juce::SHA256 (k.toUTF8()).toHexString().substring (0, 24);
}

juce::String StreamEngine::normaliseServerUrl (juce::String url)
{
    url = url.trim().upToFirstOccurrenceOf ("#", false, false);
    while (url.endsWithChar ('/'))
        url = url.dropLastCharacters (1);
    if (url.isNotEmpty() && ! url.contains ("://"))
        url = "https://" + url;
    return url;
}

juce::String StreamEngine::getErrorDetail() const
{
    std::lock_guard<std::mutex> g (errorLock);
    return errorDetail;
}

void StreamEngine::setError (const juce::String& s)
{
    std::lock_guard<std::mutex> g (errorLock);
    errorDetail = s;
}

//==============================================================================
void StreamEngine::prepare (double sampleRate, int blockSize)
{
    std::lock_guard<std::mutex> g (prepareLock);
    inputRate = sampleRate;
    inputBlock = blockSize;
    fifo.reset();

    static constexpr double q[] = { 0.5098, 0.6013, 0.9000, 2.5629 }; // Butterworth, ordem 8
    for (size_t ch = 0; ch < 2; ++ch)
    {
        pending[ch].clear();
        resampler[ch].reset();
        for (size_t i = 0; i < 4; ++i)
        {
            antiAlias[ch][i].reset();
            if (sampleRate > opusRate)
                antiAlias[ch][i].setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, 20500.0, q[i]));
            else
                antiAlias[ch][i].makeInactive();
        }
    }
}

void StreamEngine::push (const juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    if (! running.load (std::memory_order_relaxed) || numChannels < 1)
        return;

    const int n = buffer.getNumSamples();
    if (fifo.getFreeSpace() < n)
        return;

    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    for (int ch = 0; ch < 2; ++ch)
    {
        const float* src = buffer.getReadPointer (juce::jmin (ch, numChannels - 1));
        if (n1 > 0) juce::FloatVectorOperations::copy (fifoData.getWritePointer (ch, s1), src, n1);
        if (n2 > 0) juce::FloatVectorOperations::copy (fifoData.getWritePointer (ch, s2), src + n1, n2);
    }
    fifo.finishedWrite (n1 + n2);
}

void StreamEngine::drainFifo()
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
    if (n1 + n2 == 0)
        return;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto& p = pending[(size_t) ch];
        const auto old = p.size();
        p.resize (old + (size_t) (n1 + n2));
        std::copy_n (fifoData.getReadPointer (ch, s1), n1, p.data() + old);
        std::copy_n (fifoData.getReadPointer (ch, s2), n2, p.data() + old + n1);
        if (inputRate > opusRate)
            for (auto& f : antiAlias[(size_t) ch])
                f.processSamples (p.data() + old, n1 + n2);
    }
    fifo.finishedRead (n1 + n2);
}

void StreamEngine::audioLoop()
{
    std::vector<float> out[2], interleaved ((size_t) frameSize * 2);
    for (auto& o : out) o.resize ((size_t) frameSize);

    double lastFrame = juce::Time::getMillisecondCounterHiRes();

    while (! audioThread.threadShouldExit())
    {
        double silenceAfter;
        {
            std::lock_guard<std::mutex> g (prepareLock);
            drainFifo();

            const double ratio = inputRate / opusRate;
            const int needed = (int) std::ceil (frameSize * ratio) + 4;

            while ((int) pending[0].size() >= needed)
            {
                int used = frameSize;
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    if (inputRate == (double) opusRate)
                        std::copy_n (pending[ch].data(), frameSize, out[ch].data());
                    else
                        used = resampler[ch].process (ratio, pending[ch].data(), out[ch].data(),
                                                      frameSize, (int) pending[ch].size(), 0);
                }
                for (auto& p : pending)
                    p.erase (p.begin(), p.begin() + used);

                for (size_t i = 0; i < (size_t) frameSize; ++i)
                {
                    interleaved[2 * i]     = out[0][i];
                    interleaved[2 * i + 1] = out[1][i];
                }
                sendFrame (interleaved.data());
                lastFrame = juce::Time::getMillisecondCounterHiRes();
            }
            silenceAfter = juce::jmax (120.0, 3000.0 * inputBlock / inputRate);
        }

        // Algumas DAWs param de chamar o plugin quando a musica para. Mandamos
        // silencio nesse tempo para a conexao seguir viva e sem atraso acumulado.
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastFrame > silenceAfter)
        {
            std::fill (interleaved.begin(), interleaved.end(), 0.0f);
            for (double t = lastFrame; t + 20.0 <= now; t += 20.0)
            {
                sendFrame (interleaved.data());
                lastFrame = t + 20.0;
            }
            // Mantem a cadencia de 20 ms ate o audio voltar.
            while (! audioThread.threadShouldExit() && fifo.getNumReady() == 0)
            {
                if (juce::Time::getMillisecondCounterHiRes() - lastFrame >= 20.0)
                {
                    sendFrame (interleaved.data());
                    lastFrame += 20.0;
                }
                audioThread.wait (4);
            }
            lastFrame = juce::Time::getMillisecondCounterHiRes();
        }
        audioThread.wait (4);
    }
}

void StreamEngine::setInfo (const juce::String& title, const juce::String& artist)
{
    std::lock_guard<std::mutex> g (infoLock);
    infoTitle = title.substring (0, 80);
    infoArtist = artist.substring (0, 80);
}

void StreamEngine::sendPosition (const std::vector<PeerPtr>& targets)
{
    const auto text = juce::JSON::toString (makeObject ({ { "bpm", bpm.load() }, { "t", songSeconds.load() },
                                                          { "playing", playing.load() } }), true).toStdString();
    for (auto& p : targets)
    {
        try { if (p->data != nullptr && p->data->isOpen()) p->data->send (text); }
        catch (const std::exception&) {}
    }
}

void StreamEngine::sendFrame (float* interleaved)
{
    rtpTime += (uint32_t) frameSize;

    std::vector<PeerPtr> targets;
    {
        std::lock_guard<std::mutex> g (peersLock);
        for (auto& p : peers)
            if (p.second->connected && p.second->track->isOpen())
                targets.push_back (p.second);
    }
    if (targets.empty())
        return;

    // Rampa de 20 ms para o knob nao estalar.
    const float target = gain.load(), step = (target - currentGain) / (float) frameSize;
    for (int i = 0; i < frameSize; ++i)
    {
        currentGain += step;
        interleaved[2 * i] *= currentGain;
        interleaved[2 * i + 1] *= currentGain;
    }
    currentGain = target;

    if (--framesToPosition <= 0)
    {
        framesToPosition = 12; // cerca de 4 vezes por segundo
        sendPosition (targets);
    }

    opus_encoder_ctl (encoder, OPUS_SET_BITRATE (bitrate.load()));
    unsigned char packet[1275];
    const int bytes = opus_encode_float (encoder, interleaved, frameSize, packet, (int) sizeof (packet));
    if (bytes <= 0)
        return;

    auto* data = reinterpret_cast<const std::byte*> (packet);
    for (auto& p : targets)
    {
        try
        {
            p->track->sendFrame (rtc::binary (data, data + bytes),
                                 rtc::FrameInfo (p->rtp->startTimestamp + rtpTime));
        }
        catch (const std::exception&) { p->dead = true; }
    }
}

//==============================================================================
StreamEngine::PeerPtr StreamEngine::createPeer()
{
    auto peer = std::make_shared<Peer>();
    std::weak_ptr<Peer> weak = peer;

    rtc::Configuration config;
    config.iceServers.emplace_back ("stun:stun.l.google.com:19302");
    config.iceServers.emplace_back ("stun:stun.cloudflare.com:3478");
    peer->pc = std::make_shared<rtc::PeerConnection> (config);

    peer->pc->onStateChange ([weak] (rtc::PeerConnection::State s)
    {
        if (auto p = weak.lock())
        {
            using S = rtc::PeerConnection::State;
            if (s == S::Connected)                    p->connected = true;
            else if (s == S::Disconnected)            p->connected = false;
            else if (s == S::Failed || s == S::Closed) { p->connected = false; p->dead = true; }
        }
    });

    peer->pc->onGatheringStateChange ([weak] (rtc::PeerConnection::GatheringState s)
    {
        auto p = weak.lock();
        if (p == nullptr || s != rtc::PeerConnection::GatheringState::Complete)
            return;
        if (auto d = p->pc->localDescription())
        {
            std::lock_guard<std::mutex> g (p->lock);
            p->offer = juce::String (std::string (*d));
        }
    });

    const uint32_t ssrc = 1u + (std::random_device{}() & 0x7ffffffe);
    rtc::Description::Audio media ("audio", rtc::Description::Direction::SendOnly);
    media.addOpusCodec (111, "minptime=10;maxplaybackrate=48000;stereo=1;sprop-stereo=1;maxaveragebitrate=510000");
    media.addSSRC (ssrc, "audire", "audire", "mix");
    peer->track = peer->pc->addTrack (media);

    peer->rtp = std::make_shared<rtc::RtpPacketizationConfig> (ssrc, "audire", (uint8_t) 111,
                                                               rtc::OpusRtpPacketizer::DefaultClockRate);
    auto packetizer = std::make_shared<rtc::OpusRtpPacketizer> (peer->rtp);
    packetizer->addToChain (std::make_shared<rtc::RtcpSrReporter> (peer->rtp));
    peer->track->setMediaHandler (packetizer);

    peer->data = peer->pc->createDataChannel ("info");
    peer->pc->setLocalDescription();
    return peer;
}

//==============================================================================
void StreamEngine::start (const juce::String& serverUrl, const juce::String& secretKey)
{
    stop();
    server = normaliseServerUrl (serverUrl);
    key = secretKey;
    room = roomFromKey (key);
    session = randomHex (8);
    finishedPeers.clear();
    setError ({});
    status = Status::connecting;
    {
        std::lock_guard<std::mutex> g (prepareLock);
        fifo.finishedRead (fifo.getNumReady());
        for (auto& p : pending) p.clear();
    }
    running = true;
    audioThread.startThread (juce::Thread::Priority::high);
    signalThread.startThread();
}

void StreamEngine::stop()
{
    running = false;
    audioThread.signalThreadShouldExit();
    signalThread.signalThreadShouldExit();
    audioThread.notify();
    signalThread.notify();
    {
        std::lock_guard<std::mutex> g (requestLock);
        if (request != nullptr)
            request->cancel();
    }
    audioThread.stopThread (-1);
    signalThread.stopThread (-1);

    std::map<juce::String, PeerPtr> old;
    {
        std::lock_guard<std::mutex> g (peersLock);
        old.swap (peers);
    }
    numListeners = 0;
    status = Status::stopped;
}

bool StreamEngine::post (const juce::var& body, int timeoutMs, juce::var& reply, int& httpStatus)
{
    const auto url = juce::URL (server + "/api/room/" + room + "/host")
                         .withPOSTData (juce::JSON::toString (body, true));
    juce::WebInputStream* r;
    {
        std::lock_guard<std::mutex> g (requestLock);
        request = std::make_unique<juce::WebInputStream> (url, true);
        r = request.get();
    }
    r->withExtraHeaders ("Content-Type: application/json")
      .withConnectionTimeout (timeoutMs);

    const bool ok = r->connect (nullptr);
    httpStatus = ok ? r->getStatusCode() : 0;
    const auto text = ok ? r->readEntireStreamAsString() : juce::String();
    {
        std::lock_guard<std::mutex> g (requestLock);
        request.reset();
    }
    reply = juce::JSON::parse (text);
    return ok && httpStatus == 200 && reply.isObject();
}

void StreamEngine::signalLoop()
{
    bool announce = true;
    int failures = 0;

    while (! signalThread.threadShouldExit())
    {
        juce::Array<juce::var> offers;
        std::vector<PeerPtr> delivering;
        {
            std::lock_guard<std::mutex> g (peersLock);
            for (auto& [id, p] : peers)
            {
                std::lock_guard<std::mutex> pg (p->lock);
                if (p->offer.isNotEmpty() && ! p->offerDelivered)
                {
                    offers.add (makeObject ({ { "id", id }, { "sdp", p->offer } }));
                    delivering.push_back (p);
                }
            }
        }

        juce::String title, artist;
        {
            std::lock_guard<std::mutex> g (infoLock);
            title = infoTitle;
            artist = infoArtist;
        }

        juce::var reply;
        int code = 0;
        const bool ok = post (makeObject ({ { "key", key }, { "session", session },
                                            { "start", announce }, { "offers", offers },
                                            { "title", title }, { "artist", artist } }),
                              6000, reply, code);
        if (signalThread.threadShouldExit())
            break;

        if (ok)
        {
            announce = false;
            failures = 0;
            for (auto& p : delivering)
                p->offerDelivered = true;
            status = Status::online;
            handleReply (reply);
        }
        else if (code == 409)
        {
            // O mesmo link foi aberto por outra copia do plugin.
            running = false;
            status = Status::replaced;
            std::map<juce::String, PeerPtr> old;
            {
                std::lock_guard<std::mutex> g (peersLock);
                old.swap (peers);
            }
            numListeners = 0;
            return;
        }
        else if (++failures >= 2)
        {
            // Quem ja esta ouvindo continua: o audio nao depende do servidor.
            setError (code == 0 ? juce::String ("sem resposta") : "HTTP " + juce::String (code));
            status = Status::serverError;
        }

        // Consulta rapido so enquanto alguem esta entrando. Parado, a cada 3 s:
        // o servidor gratuito e dividido entre todos que usam o plugin.
        bool joining = announce;
        {
            std::lock_guard<std::mutex> g (peersLock);
            for (auto& p : peers) joining = joining || ! p.second->connected;
        }
        signalThread.wait (failures > 0 ? juce::jmin (1000 * (1 + failures), 8000) : joining ? 1000 : 3000);
    }

    juce::var ignored;
    int code = 0;
    post (makeObject ({ { "key", key }, { "session", session }, { "stop", true } }), 1500, ignored, code);
}

void StreamEngine::handleReply (const juce::var& reply)
{
    std::set<juce::String> listed;
    std::vector<PeerPtr> discarded; // destruidos fora da trava

    if (auto* list = reply["peers"].getArray())
    {
        for (auto& item : *list)
        {
            const auto id = item["id"].toString();
            const auto answer = item["answer"].toString();
            listed.insert (id);

            PeerPtr peer;
            bool isNew = false;
            {
                std::lock_guard<std::mutex> g (peersLock);
                auto it = peers.find (id);
                if (it != peers.end())
                    peer = it->second;
                else
                    isNew = finishedPeers.count (id) == 0 && (int) peers.size() < maxPeers;
            }

            try
            {
                if (isNew)
                {
                    peer = createPeer();
                    std::lock_guard<std::mutex> g (peersLock);
                    peers[id] = peer;
                }
                else if (peer != nullptr && answer.isNotEmpty() && ! peer->answerApplied)
                {
                    peer->answerApplied = true;
                    peer->pc->setRemoteDescription (rtc::Description (answer.toStdString(), "answer"));
                }
            }
            catch (const std::exception&)
            {
                if (peer != nullptr) peer->dead = true;
            }
        }
    }

    int count = 0;
    {
        std::lock_guard<std::mutex> g (peersLock);
        const auto now = juce::Time::getMillisecondCounter();
        for (auto it = peers.begin(); it != peers.end();)
        {
            auto& p = *it->second;
            const bool late = ! p.connected && now - p.createdAt > 40000;
            const bool left = ! p.connected && listed.count (it->first) == 0;
            if (p.dead || late || left)
            {
                finishedPeers.insert (it->first);
                discarded.push_back (it->second);
                it = peers.erase (it);
                continue;
            }
            count += p.connected ? 1 : 0;
            ++it;
        }
    }
    numListeners = count;
}
