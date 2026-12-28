#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PreVerbLookAndFeel.h"

enum class WaveformViewMode
{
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
                     public juce::SettableTooltipClient
{
public:
    static constexpr float kMinZoom = 1.0f;
    static constexpr float kMaxZoom = 16.0f;

    WaveformView (PreVerbAudioProcessor& proc, PreVerbLookAndFeel& lnf);

    void setViewMode (WaveformViewMode mode);
    WaveformViewMode getViewMode() const noexcept { return viewMode; }

    float getZoom() const noexcept { return zoom; }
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

private:
    enum class DragMode { None, TrimStart, TrimEnd, Pan };

    juce::Rectangle<float> getInnerBounds() const noexcept;
    float normToX (float norm, const juce::Rectangle<float>& inner) const noexcept;
    float xToNorm (float x, const juce::Rectangle<float>& inner) const noexcept;
    DragMode hitTestHandle (const juce::Point<float>& pos, const juce::Rectangle<float>& inner) const noexcept;
    void clampPan() noexcept;
    void drawWaveSilhouette (juce::Graphics& g,
                             const juce::Rectangle<float>& inner,
                             const std::array<float, SwellRenderer::kNumWaveformPeaks>& peaks,
                             juce::Colour fillColour) const;

    PreVerbAudioProcessor& processor;
    PreVerbLookAndFeel& lookAndFeel;
    WaveformViewMode viewMode = WaveformViewMode::Swell;

    float zoom = 1.0f;
    float viewStart = 0.0f; // Normalized left edge of visible window [0 .. 1 - 1/zoom]

    DragMode dragMode = DragMode::None;
    float panDragStartViewStart = 0.0f;
    float panDragStartX = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

class PreVerbAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    public juce::DragAndDropContainer,
                                    private juce::Timer
{
public:
    static constexpr int kWindowWidth = 760;
    static constexpr int kWindowHeight = 368;

    explicit PreVerbAudioProcessorEditor (PreVerbAudioProcessor&);
    ~PreVerbAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void drawTopBar (juce::Graphics& g, juce::Rectangle<int> area);
    void drawToolbarReadouts (juce::Graphics& g);
    void updateControlStates();

    PreVerbAudioProcessor& processor;
    PreVerbLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 350 };

    // Waveform toolbar controls
    juce::TextButton viewSwellButton { "SWELL" };
    juce::TextButton viewRawButton { "RAW" };
    juce::TextButton zoomOutButton { "-" };
    juce::TextButton zoomInButton { "+" };
    juce::TextButton zoomResetButton { "RESET" };

    WaveformView waveformView;

    // Control strip action buttons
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
    juce::Rectangle<int> controlStripBounds;

    // Cached visual state for dirty-flag repaint (0% CPU when idle).
    PluginState lastState = PluginState::Idle;
    int lastRenderGen = -1;
    int lastRawGen = -1;
    int lastBpmRounded = -1;
    bool lastFallbackBpm = true;
    int lastLengthIdx = -1;
    bool lastHotWarning = false;
    PreviewMode lastPreviewMode = PreviewMode::None;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreVerbAudioProcessorEditor)
};
