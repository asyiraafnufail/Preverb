#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

enum class PluginState : int
{
    Idle = 0,
    Armed = 1,
    Processing = 2,
    Ready = 3,
    Error = 4
};

struct RenderParams
{
    float sizePct = 75.0f;     // 0..100 %
    float hpfHz = 180.0f;      // 20..1000 Hz
    float lpfHz = 12000.0f;    // 1000..20000 Hz
    float curve = 0.65f;       // 0.0 linear .. 1.0 exponential
    int lengthIndex = 3;       // 0..4 -> 0.5, 1, 2, 4, 8 beats
    double bpm = 120.0;
    double sampleRate = 44100.0;
    float trimStart = 0.0f;    // 0.0..1.0 normalized dry slice start
    float trimEnd = 1.0f;      // 0.0..1.0 normalized dry slice end
    float outputDb = -3.0f;    // -24.0..0.0 dB output trim after -1.0 dBTP normalize
};

struct RenderResult
{
    bool success = false;
    juce::AudioBuffer<float> buffer;
    std::array<float, 2048> peaks {};
    juce::File exportedFile;
    juce::String errorMessage;
};

class SwellRenderer : public juce::Thread
{
public:
    static constexpr size_t kNumWaveformPeaks = 2048;
    static constexpr float kReverbDamping = 0.30f;
    static constexpr float kNormalizeCeiling = 0.891250938f; // -1.0 dBTP
    static constexpr float kMicroFadeMs = 5.0f;

    SwellRenderer();
    ~SwellRenderer() override;

    static double beatsForLengthIndex (int index) noexcept;
    static int computeTargetSamples (int lengthIndex, double bpm, double sampleRate) noexcept;
    static std::array<float, kNumWaveformPeaks> computePeaks (const juce::AudioBuffer<float>& buffer) noexcept;
    static constexpr int kDefaultMaxBounceFiles = 30;
    static juce::File getDefaultBouncesDir();
    static void pruneOldBounces (const juce::File& bounceDir, int maxFilesToKeep = kDefaultMaxBounceFiles);
    static bool writeWavFile (const juce::AudioBuffer<float>& buffer,
                              double sampleRate,
                              const juce::File& targetFile,
                              juce::String& outError);

    static RenderResult renderSwell (const juce::AudioBuffer<float>& drySlice,
                                     const RenderParams& params,
                                     const juce::File& bounceDirOverride = juce::File());

    // Called from non-audio threads or when handing off a captured dry slice.
    void setDrySliceAndRender (const juce::AudioBuffer<float>& newDrySlice,
                               const RenderParams& params);

    // Called when DSP parameters or trim range change and a dry slice is already cached.
    void requestReRender (const RenderParams& params);

    bool hasCachedDrySlice() const noexcept;
    int getCachedDryNumSamples() const noexcept { return cachedDryNumSamples.load (std::memory_order_acquire); }
    void clearError();

    // Thread-safe state / output accessors.
    PluginState getState() const noexcept { return static_cast<PluginState> (state.load (std::memory_order_acquire)); }
    void setState (PluginState newState) noexcept { state.store (static_cast<int> (newState), std::memory_order_release); }

    juce::String getErrorMessage() const;
    void setErrorState (const juce::String& message);

    std::array<float, kNumWaveformPeaks> getWaveformPeaks() const;
    std::array<float, kNumWaveformPeaks> getRawWaveformPeaks() const;
    juce::File getLastExportedFile() const;

    // Lock-free triple-buffered reads for the real-time audio thread (audition playback).
    const juce::AudioBuffer<float>* getActiveRenderBufferForAudio() const noexcept;
    int getActiveRenderGeneration() const noexcept { return activeRenderGen.load (std::memory_order_acquire); }

    const juce::AudioBuffer<float>* getActiveRawBufferForAudio() const noexcept;
    int getActiveRawGeneration() const noexcept { return activeRawGen.load (std::memory_order_acquire); }

private:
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

    // Triple-buffer style slots so the audio thread can safely read without locks.
    static constexpr int kNumSlots = 3;
    std::array<juce::AudioBuffer<float>, kNumSlots> renderSlots;
    std::atomic<int> activeSlot { -1 };
    int writeSlotCursor = 0;

    std::array<juce::AudioBuffer<float>, kNumSlots> rawSlots;
    std::atomic<int> activeRawSlot { -1 };
    int writeRawSlotCursor = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellRenderer)
};
