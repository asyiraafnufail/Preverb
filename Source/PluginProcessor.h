#pragma once

#include <JuceHeader.h>
#include "SwellRenderer.h"
#include <atomic>
#include <vector>

enum class PreviewMode : int
{
    None = 0,
    Swell = 1,
    Raw = 2,
    Mix = 3
};

class PreVerbAudioProcessor : public juce::AudioProcessor,
                              private juce::AudioProcessorValueTreeState::Listener,
                              private juce::Timer
{
public:
    static constexpr float kHotInputThresholdLinear = 1.12201845f; // +1.0 dBFS (non-blocking warning)
    static constexpr float kPreRollCapacityMs = 100.0f;            // >= 50 ms ring buffer
    static constexpr float kPreRollPrependMs = 20.0f;              // 20 ms consonant pre-roll
    static constexpr float kMinBlockSpan = 0.004f;
    static constexpr double kMaxLongRecordSeconds = 120.0;
    static constexpr int kRecFifoCapacity = 65536;

    static constexpr const char* kParamSliceMs = "sliceMs";
    static constexpr const char* kParamThreshDb = "threshDb";
    static constexpr const char* kParamLength = "lengthChoice";
    static constexpr const char* kParamSize = "size";
    static constexpr const char* kParamHpfHz = "hpfHz";
    static constexpr const char* kParamLpfHz = "lpfHz";
    static constexpr const char* kParamCurve = "curve";
    static constexpr const char* kParamOutputDb = "outputDb";

    PreVerbAudioProcessor();
    ~PreVerbAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Capture & File Load actions
    void toggleArm();
    void triggerManualCaptureNow();
    void toggleLongRecord();
    bool isLongRecording() const noexcept { return longRecordingActive.load (std::memory_order_acquire); }
    double getLongRecordSeconds() const noexcept;
    bool loadAudioFile (const juce::File& file);

    // Audition playback
    void triggerPreview (PreviewMode mode, float startNorm = 0.0f, float endNorm = 1.0f);
    void triggerPreviewSwell() { triggerPreview (PreviewMode::Swell, 0.0f, 1.0f); }
    void triggerPreviewRaw() { triggerPreview (PreviewMode::Raw, 0.0f, 1.0f); }
    void stopPreview() noexcept;

    void setLoopEnabled (bool shouldLoop) noexcept { loopEnabled.store (shouldLoop, std::memory_order_release); }
    bool isLoopEnabled() const noexcept { return loopEnabled.load (std::memory_order_acquire); }

    PreviewMode getActivePreviewMode() const noexcept { return static_cast<PreviewMode> (activePreviewMode.load (std::memory_order_acquire)); }
    bool isPreviewPlaying() const noexcept { return getActivePreviewMode() != PreviewMode::None; }
    float getPreviewProgressNorm() const noexcept { return previewProgressNorm.load (std::memory_order_acquire); }

    // Multi-block timeline management (message thread)
    bool isTimelineMode() const noexcept { return timelineMode.load (std::memory_order_acquire); }
    std::vector<SwellBlock> getBlocks() const;
    int getBlockCount() const noexcept { return blockCountAtomic.load (std::memory_order_acquire); }
    int getBlocksGeneration() const noexcept { return blocksGen.load (std::memory_order_acquire); }

    int addBlock (float startNorm, float endNorm);
    void updateBlock (int index, float startNorm, float endNorm, bool triggerRender);
    void removeBlock (int index);
    void clearBlocks();
    void undoBlocks();
    void redoBlocks();
    bool canUndo() const;
    bool canRedo() const;

    void setSelectedBlockIndex (int index) noexcept { selectedBlockIndex.store (index, std::memory_order_release); }
    int getSelectedBlockIndex() const noexcept { return selectedBlockIndex.load (std::memory_order_acquire); }

    // Single-clip compatibility accessors
    float getTrimStartNorm() const noexcept { return trimStartNorm.load (std::memory_order_acquire); }
    float getTrimEndNorm() const noexcept { return trimEndNorm.load (std::memory_order_acquire); }
    void setTrimRange (float startNorm, float endNorm, bool triggerRender);

    // State & render output accessors
    PluginState getPluginState() const noexcept { return renderer.getState(); }
    int getActiveRenderGeneration() const noexcept { return renderer.getActiveRenderGeneration(); }
    int getActiveRawGeneration() const noexcept { return renderer.getActiveRawGeneration(); }
    bool hasCachedDrySlice() const noexcept { return renderer.hasCachedDrySlice(); }
    bool hasRenderedSwell() const noexcept { return renderer.hasRenderedSwell(); }
    juce::String getErrorMessage() const { return renderer.getErrorMessage(); }
    std::array<float, SwellRenderer::kNumWaveformPeaks> getWaveformPeaks() const { return renderer.getWaveformPeaks(); }
    std::array<float, SwellRenderer::kNumWaveformPeaks> getRawWaveformPeaks() const { return renderer.getRawWaveformPeaks(); }
    double getCachedDryDurationMs() const noexcept;
    juce::File getLastExportedFile() const { return renderer.getLastExportedFile(); }

    double getHostBpm() const noexcept { return hostBpm.load (std::memory_order_acquire); }
    bool isUsingFallbackBpm() const noexcept { return usingFallbackBpm.load (std::memory_order_acquire); }
    float getLiveInputPeak() const noexcept { return liveInputPeak.load (std::memory_order_acquire); }
    bool hasHotInputWarning() const noexcept { return hotInputWarning.load (std::memory_order_acquire); }
    float getThresholdDb() const noexcept { return threshDbAtomic.load (std::memory_order_acquire); }
    int getActiveLengthIndex() const noexcept;

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void timerCallback() override;
    RenderParams collectRenderParams() const;
    void pushUndoSnapshotLocked();
    void syncBlockAtomicsLocked();
    void finishLongRecording();

    juce::AudioProcessorValueTreeState apvts;
    SwellRenderer renderer;
    juce::AudioFormatManager formatManager;

    double currentSampleRate = 44100.0;

    // Circular pre-roll ring buffer (audio thread only)
    juce::AudioBuffer<float> preRollBuffer;
    int preRollCapacity = 4410;
    int preRollWritePos = 0;

    // Short staging capture buffer (ARM / NOW)
    juce::AudioBuffer<float> stagingCaptureBuffer;
    int captureTargetSamples = 0;
    int captureWritePos = 0;
    bool isCapturing = false;
    bool captureClipped = false;
    std::atomic<bool> captureHandOffReady { false };
    std::atomic<int> captureHandOffSamples { 0 };
    std::atomic<bool> captureHandOffClipped { false };

    // Lock-free FIFO for long REC mode (up to 120 seconds)
    juce::AbstractFifo recFifo { kRecFifoCapacity };
    juce::AudioBuffer<float> recFifoBuffer { 2, kRecFifoCapacity };
    std::atomic<bool> longRecordingActive { false };
    std::atomic<bool> longRecClipped { false };
    std::vector<float> longRecAccumL;
    std::vector<float> longRecAccumR;
    std::atomic<int> longRecSamplesCollected { 0 };

    // Multi-block timeline state (message thread protected)
    mutable juce::CriticalSection blockLock;
    std::vector<SwellBlock> blocks;
    std::vector<std::vector<SwellBlock>> undoStack;
    std::vector<std::vector<SwellBlock>> redoStack;
    std::atomic<bool> timelineMode { false };
    std::atomic<int> blockCountAtomic { 0 };
    std::atomic<int> blocksGen { 0 };
    std::atomic<int> selectedBlockIndex { -1 };

    // Cached parameters for lock-free audio thread reads
    std::atomic<float> sliceMsAtomic { 350.0f };
    std::atomic<float> threshDbAtomic { -36.0f };
    std::atomic<float> triggerThresholdLinear { 0.0158489319f };
    std::atomic<float> outputGainAtomic { 0.70794578f };
    std::atomic<bool> armRequested { false };
    std::atomic<bool> manualCaptureRequested { false };
    std::atomic<float> trimStartNorm { 0.0f };
    std::atomic<float> trimEndNorm { 1.0f };

    // Host tempo tracking
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> usingFallbackBpm { true };

    // Live metering
    std::atomic<float> liveInputPeak { 0.0f };
    std::atomic<bool> hotInputWarning { false };

    // Audition playback state (audio thread)
    std::atomic<int> requestedPreviewMode { static_cast<int> (PreviewMode::None) };
    std::atomic<float> requestedPreviewStartNorm { 0.0f };
    std::atomic<float> requestedPreviewEndNorm { 1.0f };
    std::atomic<int> activePreviewMode { static_cast<int> (PreviewMode::None) };
    std::atomic<bool> previewStopRequested { false };
    std::atomic<bool> loopEnabled { false };
    std::atomic<float> previewProgressNorm { -1.0f };
    int previewReadPos = 0;
    int previewStartSample = 0;
    int previewEndSample = 0;
    int previewTotalSamples = 1;
    int previewLastRenderGen = -1;
    int previewLastRawGen = -1;

    std::atomic<bool> reRenderPending { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreVerbAudioProcessor)
};
