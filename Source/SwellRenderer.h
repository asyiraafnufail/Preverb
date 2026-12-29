#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

enum class PluginState : int
{
    Idle = 0,
    Armed = 1,
    Processing = 2,
    Ready = 3,
    Error = 4,
    Recording = 5
};

struct SwellBlock
{
    float startNorm = 0.0f; // 0.0..1.0 normalized start position in source audio
    float endNorm   = 1.0f; // 0.0..1.0 normalized end position in source audio
};

struct RenderParams
{
    float sizePct = 85.0f;     // 0..100 %
    float hpfHz = 180.0f;      // 20..1000 Hz
    float lpfHz = 12000.0f;    // 1000..20000 Hz
    float curve = 0.30f;       // 0.0 early full-bar .. 1.0 late tight rush
    int lengthIndex = 3;       // 0..4 -> 0.5, 1, 2, 4, 8 beats
    double bpm = 120.0;
    double sampleRate = 44100.0;
    float trimStart = 0.0f;    // Single-clip trim start
    float trimEnd = 1.0f;      // Single-clip trim end
    float outputDb = -3.0f;    // -24.0..0.0 dB output trim after -1.0 dBTP normalize
    bool timelineMode = false; // True when rendering multi-block / long audio timeline
    std::vector<SwellBlock> blocks;
};

struct RenderResult
{
    bool success = false;
    juce::AudioBuffer<float> buffer;
    std::array<float, 4096> peaks {};
    juce::File exportedFile;
    juce::String errorMessage;
};

class SwellRenderer : public juce::Thread
{
public:
    static constexpr size_t kNumWaveformPeaks = 4096;
    static constexpr float kReverbDamping = 0.30f;
    static constexpr float kNormalizeCeiling = 0.891250938f; // -1.0 dBTP
    static constexpr float kMicroFadeMs = 5.0f;
    static constexpr int kDefaultMaxBounceFiles = 30;

    SwellRenderer();
    ~SwellRenderer() override;

    static double beatsForLengthIndex (int index) noexcept;
    static int computeTargetSamples (int lengthIndex, double bpm, double sampleRate) noexcept;
    static std::array<float, kNumWaveformPeaks> computePeaks (const juce::AudioBuffer<float>& buffer) noexcept;
    static juce::File getDefaultBouncesDir();
    static void pruneOldBounces (const juce::File& bounceDir, int maxFilesToKeep = kDefaultMaxBounceFiles);
    static bool writeWavFile (const juce::AudioBuffer<float>& buffer,
                              double sampleRate,
                              const juce::File& targetFile,
                              juce::String& outError);

    // Core single-block DSP renderer (also used by renderTimeline without WAV I/O).
    static bool renderSingleBlockBuffer (const juce::AudioBuffer<float>& drySlice,
                                         int startSample,
                                         int endSample,
                                         const RenderParams& params,
                                         juce::AudioBuffer<float>& outBuffer,
                                         juce::String& outError);

    // Single short capture render + WAV export (backwards-compatible with v1.0).
    static RenderResult renderSwell (const juce::AudioBuffer<float>& drySlice,
                                     const RenderParams& params,
                                     const juce::File& bounceDirOverride = juce::File());

    // Multi-block full-timeline render (1:1 sample-aligned with sourceAudio) + WAV export.
    static RenderResult renderTimeline (const juce::AudioBuffer<float>& sourceAudio,
                                        const RenderParams& params,
                                        const juce::File& bounceDirOverride = juce::File());

    // Publish dry audio and immediately start background render.
    void setDrySliceAndRender (const juce::AudioBuffer<float>& newDrySlice,
                               const RenderParams& params);

    // Publish long source audio (from file drag-in or REC) without rendering yet (user draws blocks first).
    void setSourceAudioOnly (const juce::AudioBuffer<float>& newSource);

    // Clear rendered swell buffer (e.g., when user clicks CLEAR blocks) while keeping source audio.
    void clearRenderedSwell();

    // Called when DSP parameters or blocks change and source audio is cached.
    void requestReRender (const RenderParams& params);

    bool hasCachedDrySlice() const noexcept;
    bool hasRenderedSwell() const noexcept { return activeSlot.load (std::memory_order_acquire) >= 0; }
    int getCachedDryNumSamples() const noexcept { return cachedDryNumSamples.load (std::memory_order_acquire); }
    void clearError();

    PluginState getState() const noexcept { return static_cast<PluginState> (state.load (std::memory_order_acquire)); }
    void setState (PluginState newState) noexcept { state.store (static_cast<int> (newState), std::memory_order_release); }

    juce::String getErrorMessage() const;
    void setErrorState (const juce::String& message);

    std::array<float, kNumWaveformPeaks> getWaveformPeaks() const;
    std::array<float, kNumWaveformPeaks> getRawWaveformPeaks() const;
    juce::File getLastExportedFile() const;

    // Lock-free triple-buffered reads for the real-time audio thread.
    const juce::AudioBuffer<float>* getActiveRenderBufferForAudio() const noexcept;
    int getActiveRenderGeneration() const noexcept { return activeRenderGen.load (std::memory_order_acquire); }

    const juce::AudioBuffer<float>* getActiveRawBufferForAudio() const noexcept;
    int getActiveRawGeneration() const noexcept { return activeRawGen.load (std::memory_order_acquire); }

private:
    void publishRawSource (const juce::AudioBuffer<float>& newSource);
    void run() override;

    std::atomic<int> state { static_cast<int> (PluginState::Idle) };
    std::atomic<int> requestedGen { 0 };
    std::atomic<int> activeRenderGen { 0 };
    std::atomic<int> activeRawGen { 0 };
    std::atomic<bool> hasDrySlice { false };
    std::atomic<int> cachedDryNumSamples { 0 };

    juce::CriticalSection inputLock;
    juce::AudioBuffer<float> cachedDrySlice;
    RenderParams pendingParams;

    juce::CriticalSection metaLock;
    std::array<float, kNumWaveformPeaks> waveformPeaks {};
    std::array<float, kNumWaveformPeaks> rawPeaks {};
    juce::File lastExportedFile;
    juce::String lastErrorMessage;

    static constexpr int kNumSlots = 3;
    std::array<juce::AudioBuffer<float>, kNumSlots> renderSlots;
    std::atomic<int> activeSlot { -1 };
    int writeSlotCursor = 0;

    std::array<juce::AudioBuffer<float>, kNumSlots> rawSlots;
    std::atomic<int> activeRawSlot { -1 };
    int writeRawSlotCursor = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellRenderer)
};
