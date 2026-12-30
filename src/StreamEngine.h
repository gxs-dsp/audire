#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

struct OpusEncoder;

// Copia o audio da DAW, comprime em Opus e envia por WebRTC direto para cada
// navegador. O servidor so apresenta os dois lados; o audio nao passa por ele.
class StreamEngine
{
public:
    enum class Status { stopped, connecting, online, serverError, replaced };

    StreamEngine();
    ~StreamEngine();

    // --- Thread de audio (sem travas nem alocacao) ---
    void push (const juce::AudioBuffer<float>& buffer, int numChannels) noexcept;

    // --- Fora da thread de audio ---
    void prepare (double sampleRate, int blockSize);
    void start (const juce::String& serverUrl, const juce::String& secretKey);
    void stop();
    bool isRunning() const noexcept        { return running.load(); }

    void setBitrate (int bitsPerSecond) noexcept { bitrate.store (bitsPerSecond); }
    int  getNumListeners() const noexcept  { return numListeners.load(); }
    Status getStatus() const noexcept      { return status.load(); }
    juce::String getErrorDetail() const;

    void setGain (float linear) noexcept         { gain.store (linear); }

    // O que o ouvinte ve. Titulo e nome passam pelo servidor para aparecer antes
    // do play; tempo e bpm vao direto para o navegador, junto com o audio.
    void setInfo (const juce::String& title, const juce::String& artist);
    std::atomic<double> bpm { 0.0 }, songSeconds { 0.0 };
    std::atomic<bool> playing { false };

    static juce::String createSecretKey();
    static juce::String roomFromKey (const juce::String& secretKey);
    static juce::String normaliseServerUrl (juce::String url);

private:
    struct Peer;
    using PeerPtr = std::shared_ptr<Peer>;

    struct LoopThread : juce::Thread
    {
        LoopThread (const juce::String& name, std::function<void()> f)
            : juce::Thread (name), body (std::move (f)) {}
        void run() override { body(); }
        std::function<void()> body;
    };

    void audioLoop();
    void signalLoop();
    void drainFifo();
    void sendFrame (float* interleaved);
    void sendPosition (const std::vector<PeerPtr>&);
    PeerPtr createPeer();
    void handleReply (const juce::var& reply);
    bool post (const juce::var& body, int timeoutMs, juce::var& reply, int& httpStatus);
    void setError (const juce::String&);

    static constexpr int opusRate = 48000, frameSize = 960, maxPeers = 8;

    // Audio
    juce::AbstractFifo fifo { 1 << 17 };
    juce::AudioBuffer<float> fifoData { 2, 1 << 17 };
    std::atomic<bool> running { false };
    std::atomic<int> bitrate { 256000 };
    std::atomic<float> gain { 1.0f };
    float currentGain = 1.0f;
    int framesToPosition = 0;
    std::mutex prepareLock;
    double inputRate = 48000.0;
    int inputBlock = 512;
    std::array<std::vector<float>, 2> pending;
    std::array<juce::WindowedSincInterpolator, 2> resampler;
    std::array<std::array<juce::IIRFilter, 4>, 2> antiAlias;
    OpusEncoder* encoder = nullptr;
    uint32_t rtpTime = 0;

    // Conexoes
    std::mutex peersLock;
    std::map<juce::String, PeerPtr> peers;
    std::set<juce::String> finishedPeers;
    std::atomic<int> numListeners { 0 };

    // Sinalizacao
    juce::String server, key, room, session;
    std::mutex requestLock;
    std::unique_ptr<juce::WebInputStream> request;
    std::atomic<Status> status { Status::stopped };
    mutable std::mutex errorLock;
    juce::String errorDetail;
    std::mutex infoLock;
    juce::String infoTitle, infoArtist;

    LoopThread audioThread  { "Audire audio",  [this] { audioLoop(); } };
    LoopThread signalThread { "Audire sinal",  [this] { signalLoop(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreamEngine)
};
