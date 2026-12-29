#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PreVerbLookAndFeel.h"

enum class WaveformViewMode
{
    Mix,
    Swell,
    Raw
};

class PreVerbKnobControl : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    PreVerbKnobControl (PreVerbLookAndFeel& lnf,
                        const juce::String& labelText,
                        juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& paramID,
                        std::function<juce::String (double)> valueFormatter,
                        int focusOrderIndex,
                        const juce::String& tooltipText);
    ~PreVerbKnobControl() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void refreshReadout();

    juce::Slider& getSlider() noexcept { return slider; }

private:
    PreVerbLookAndFeel& lookAndFeelRef;
    juce::String label;
    std::function<juce::String (double)> formatter;

    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> valueBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreVerbKnobControl)
};

class DragWavButton : public juce::TextButton
{
public:
    DragWavButton (PreVerbAudioProcessor& proc);

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

private:
    PreVerbAudioProcessor& processorRef;
    bool dragStarted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DragWavButton)
};

class WaveformView : public juce::Component,
                     public juce::SettableTooltipClient,
                     public juce::FileDragAndDropTarget
{
public:
    static constexpr float kMinZoom = 1.0f;
    static constexpr float kMaxZoom = 32.0f;

    WaveformView (PreVerbAudioProcessor& proc, PreVerbLookAndFeel& lnf);

    std::function<void()> onViewportChanged;
    std::function<void()> onBlocksChanged;
    std::function<void()> onFileLoaded;

    void setViewMode (WaveformViewMode mode);
    WaveformViewMode getViewMode() const noexcept { return viewMode; }

    float getZoom() const noexcept { return zoom; }
    float getViewStart() const noexcept { return viewStart; }
    void setViewStart (float newStart);
    void setZoom (float newZoom, float anchorNorm = 0.5f);
    void zoomBy (float factor, float anchorNorm = 0.5f);
    void resetZoom();

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    enum class DragMode { None, ResizeStart, ResizeEnd, DrawNewBlock, Pan };

    juce::Rectangle<float> getInnerBounds() const noexcept;
    float normToX (float norm, const juce::Rectangle<float>& inner) const noexcept;
    float xToNorm (float x, const juce::Rectangle<float>& inner) const noexcept;
    bool hitTestBlockEdge (const juce::Point<float>& pos,
                           const juce::Rectangle<float>& inner,
                           int& outBlockIdx,
                           DragMode& outEdge) const;
    int hitTestBlockBody (const juce::Point<float>& pos, const juce::Rectangle<float>& inner) const;
    void clampPan() noexcept;
    void drawWaveSilhouette (juce::Graphics& g,
                             const juce::Rectangle<float>& inner,
                             const std::array<float, SwellRenderer::kNumWaveformPeaks>& peaks,
                             juce::Colour fillColour) const;

    PreVerbAudioProcessor& processor;
    PreVerbLookAndFeel& lookAndFeel;
    WaveformViewMode viewMode = WaveformViewMode::Mix;

    float zoom = 1.0f;
    float viewStart = 0.0f;

    DragMode dragMode = DragMode::None;
    int activeDragBlockIdx = -1;
    float drawAnchorNorm = 0.0f;
    float drawCurrentNorm = 0.0f;
    float panDragStartViewStart = 0.0f;
    float panDragStartX = 0.0f;
    bool fileDragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

class MinimapView : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    MinimapView (PreVerbAudioProcessor& proc, WaveformView& mainWave);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    void scrubToX (float x);

    PreVerbAudioProcessor& processor;
    WaveformView& mainWaveform;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MinimapView)
};

class PreVerbAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    public juce::DragAndDropContainer,
                                    private juce::Timer
{
public:
    static constexpr int kWindowWidth = 820;
    static constexpr int kWindowHeight = 440;

    explicit PreVerbAudioProcessorEditor (PreVerbAudioProcessor&);
    ~PreVerbAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    void drawTopBar (juce::Graphics& g, juce::Rectangle<int> area);
    void drawToolbarReadouts (juce::Graphics& g);
    void updateControlStates();
    void computePreviewRange (float& outStartNorm, float& outEndNorm) const;

    PreVerbAudioProcessor& processor;
    PreVerbLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 350 };

    // Waveform toolbar controls
    juce::TextButton viewMixButton { "MIX" };
    juce::TextButton viewSwellButton { "SWELL" };
    juce::TextButton viewRawButton { "RAW" };
    juce::TextButton undoButton { "UNDO" };
    juce::TextButton redoButton { "REDO" };
    juce::TextButton clearButton { "CLEAR" };
    juce::TextButton loopButton { "LOOP" };
    juce::TextButton zoomOutButton { "-" };
    juce::TextButton zoomInButton { "+" };
    juce::TextButton zoomResetButton { "RESET" };

    WaveformView waveformView;
    MinimapView minimapView;

    // Control strip action buttons
    juce::TextButton recButton { "REC" };
    juce::TextButton armButton { "ARM" };
    juce::TextButton nowButton { "NOW" };
    juce::TextButton playButton { "PLAY" };
    juce::TextButton rawPlayButton { "RAW" };
    DragWavButton dragWavButton;

    // 8 rotary knobs
    std::unique_ptr<PreVerbKnobControl> sliceKnob;
    std::unique_ptr<PreVerbKnobControl> threshKnob;
    std::unique_ptr<PreVerbKnobControl> lengthKnob;
    std::unique_ptr<PreVerbKnobControl> sizeKnob;
    std::unique_ptr<PreVerbKnobControl> hpfKnob;
    std::unique_ptr<PreVerbKnobControl> lpfKnob;
    std::unique_ptr<PreVerbKnobControl> curveKnob;
    std::unique_ptr<PreVerbKnobControl> outKnob;

    juce::Rectangle<int> topBarBounds;
    juce::Rectangle<int> toolbarBounds;
    juce::Rectangle<int> durationReadoutBounds;
    juce::Rectangle<int> zoomReadoutBounds;
    juce::Rectangle<int> waveformBounds;
    juce::Rectangle<int> minimapBounds;
    juce::Rectangle<int> controlStripBounds;

    // Cached visual state for dirty-flag repaint (0% CPU when idle).
    PluginState lastState = PluginState::Idle;
    int lastRenderGen = -1;
    int lastRawGen = -1;
    int lastBlocksGen = -1;
    int lastBpmRounded = -1;
    bool lastFallbackBpm = true;
    int lastLengthIdx = -1;
    bool lastHotWarning = false;
    PreviewMode lastPreviewMode = PreviewMode::None;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreVerbAudioProcessorEditor)
};
