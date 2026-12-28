#include "PluginEditor.h"
#include <cmath>

namespace
{
    juce::String formatLengthChoice (double v)
    {
        static const char* kLabels[] = { "1/2 Beat", "1 Beat", "2 Beats", "1 Bar", "2 Bars" };
        const int idx = juce::jlimit (0, 4, static_cast<int> (std::llround (v)));
        return kLabels[idx];
    }

    int subdivisionsForLengthIndex (int idx) noexcept
    {
        switch (juce::jlimit (0, 4, idx))
        {
            case 0: return 2;
            case 1: return 4;
            case 2: return 4;
            case 3: return 4;
            case 4: return 8;
            default: return 4;
        }
    }
}

// =============================================================================
PreVerbKnobControl::PreVerbKnobControl (PreVerbLookAndFeel& lnf,
                                        const juce::String& labelText,
                                        juce::AudioProcessorValueTreeState& apvts,
                                        const juce::String& paramID,
                                        std::function<juce::String (double)> valueFormatter,
                                        int focusOrderIndex,
                                        const juce::String& tooltipText)
    : lookAndFeelRef (lnf),
      label (labelText),
      formatter (std::move (valueFormatter))
{
    setTooltip (tooltipText);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    slider.setWantsKeyboardFocus (true);
    slider.setExplicitFocusOrder (focusOrderIndex);
    slider.setTitle (labelText);
    slider.setTooltip (tooltipText);
    slider.onValueChange = [this] { repaint(); };
    slider.setLookAndFeel (&lookAndFeelRef);

    if (auto* param = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);
}

PreVerbKnobControl::~PreVerbKnobControl()
{
    slider.setLookAndFeel (nullptr);
}

void PreVerbKnobControl::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (16);
    valueBounds = area.removeFromBottom (18);
    const int dialSize = juce::jmin (area.getWidth(), area.getHeight());
    slider.setBounds (area.withSizeKeepingCentre (dialSize, dialSize));
}

void PreVerbKnobControl::paint (juce::Graphics& g)
{
    g.setFont (lookAndFeelRef.getMediumFont (10.0f).withExtraKerningFactor (0.04f));
    g.setColour (PreVerbTheme::textMuted);
    g.drawText (label, labelBounds, juce::Justification::centred, false);

    g.setFont (lookAndFeelRef.getSemiBoldFont (12.0f));
    g.setColour (slider.isEnabled() ? PreVerbTheme::textPrimary : PreVerbTheme::textMuted);
    const auto text = formatter ? formatter (slider.getValue()) : juce::String (slider.getValue(), 1);
    g.drawText (text, valueBounds, juce::Justification::centred, false);
}

void PreVerbKnobControl::refreshReadout()
{
    repaint();
}

// =============================================================================
DragWavButton::DragWavButton (PreVerbAudioProcessor& proc)
    : juce::TextButton ("DRAG WAV"),
      processorRef (proc)
{
}

void DragWavButton::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    juce::TextButton::mouseDown (e);
}

void DragWavButton::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || dragStarted)
        return;

    if (e.getDistanceFromDragStart() >= 4)
    {
        const auto wavFile = processorRef.getLastExportedFile();
        if (wavFile.existsAsFile())
        {
            dragStarted = true;
            juce::StringArray files;
            files.add (wavFile.getFullPathName());
            juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
        }
    }
}

// =============================================================================
WaveformView::WaveformView (PreVerbAudioProcessor& proc, PreVerbLookAndFeel& lnf)
    : processor (proc),
      lookAndFeel (lnf)
{
    setOpaque (false);
}

void WaveformView::setViewMode (WaveformViewMode mode)
{
    if (viewMode != mode)
    {
        viewMode = mode;
        repaint();
    }
}

void WaveformView::clampPan() noexcept
{
    const float span = 1.0f / zoom;
    viewStart = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - span), viewStart);
}

void WaveformView::setZoom (float newZoom, float anchorNorm)
{
    const float oldZoom = zoom;
    const float clamped = juce::jlimit (kMinZoom, kMaxZoom, newZoom);
    if (std::abs (clamped - oldZoom) < 0.0001f)
        return;

    const float oldSpan = 1.0f / oldZoom;
    const float newSpan = 1.0f / clamped;
    const float anchorFrac = juce::jlimit (0.0f, 1.0f, anchorNorm);
    const float docAnchor = viewStart + anchorFrac * oldSpan;

    zoom = clamped;
    viewStart = docAnchor - anchorFrac * newSpan;
    clampPan();
    repaint();
}

void WaveformView::zoomBy (float factor, float anchorNorm)
{
    setZoom (zoom * factor, anchorNorm);
}

void WaveformView::resetZoom()
{
    zoom = 1.0f;
    viewStart = 0.0f;
    repaint();
}

juce::Rectangle<float> WaveformView::getInnerBounds() const noexcept
{
    return getLocalBounds().reduced (8, 8).toFloat();
}

float WaveformView::normToX (float norm, const juce::Rectangle<float>& inner) const noexcept
{
    const float span = 1.0f / zoom;
    const float frac = (norm - viewStart) / span;
    return inner.getX() + frac * inner.getWidth();
}

float WaveformView::xToNorm (float x, const juce::Rectangle<float>& inner) const noexcept
{
    if (inner.getWidth() <= 0.0f)
        return 0.0f;
    const float span = 1.0f / zoom;
    const float frac = (x - inner.getX()) / inner.getWidth();
    return viewStart + frac * span;
}

WaveformView::DragMode WaveformView::hitTestHandle (const juce::Point<float>& pos,
                                                    const juce::Rectangle<float>& inner) const noexcept
{
    if (viewMode != WaveformViewMode::Raw || ! processor.hasCachedDrySlice())
        return DragMode::None;

    const float sx = normToX (processor.getTrimStartNorm(), inner);
    const float ex = normToX (processor.getTrimEndNorm(), inner);
    constexpr float hitHalfWidth = 8.0f;

    const float ds = std::abs (pos.x - sx);
    const float de = std::abs (pos.x - ex);

    if (ds <= hitHalfWidth && ds <= de)
        return DragMode::TrimStart;
    if (de <= hitHalfWidth)
        return DragMode::TrimEnd;

    return DragMode::None;
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    const auto hit = hitTestHandle (e.position, inner);
    if (hit == DragMode::TrimStart || hit == DragMode::TrimEnd)
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (zoom > 1.01f && inner.contains (e.position))
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    const auto hit = hitTestHandle (e.position, inner);
    if (hit != DragMode::None)
    {
        dragMode = hit;
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        return;
    }

    if (zoom > 1.01f && inner.contains (e.position))
    {
        dragMode = DragMode::Pan;
        panDragStartViewStart = viewStart;
        panDragStartX = e.position.x;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    else
    {
        dragMode = DragMode::None;
    }
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    if (dragMode == DragMode::TrimStart)
    {
        const float n = juce::jlimit (0.0f, 1.0f, xToNorm (e.position.x, inner));
        const float endN = processor.getTrimEndNorm();
        processor.setTrimRange (juce::jmin (n, endN - PreVerbAudioProcessor::kMinTrimSpan), endN, false);
        repaint();
    }
    else if (dragMode == DragMode::TrimEnd)
    {
        const float n = juce::jlimit (0.0f, 1.0f, xToNorm (e.position.x, inner));
        const float startN = processor.getTrimStartNorm();
        processor.setTrimRange (startN, juce::jmax (n, startN + PreVerbAudioProcessor::kMinTrimSpan), false);
        repaint();
    }
    else if (dragMode == DragMode::Pan && inner.getWidth() > 0.0f)
    {
        const float dx = e.position.x - panDragStartX;
        const float span = 1.0f / zoom;
        viewStart = panDragStartViewStart - (dx / inner.getWidth()) * span;
        clampPan();
        repaint();
    }
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::TrimStart || dragMode == DragMode::TrimEnd)
    {
        // Trigger background reverse-swell re-render once trim drag finishes.
        processor.setTrimRange (processor.getTrimStartNorm(), processor.getTrimEndNorm(), true);
    }
    dragMode = DragMode::None;
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    const auto hit = hitTestHandle (e.position, inner);
    if (hit == DragMode::TrimStart)
    {
        processor.setTrimRange (0.0f, processor.getTrimEndNorm(), true);
        repaint();
    }
    else if (hit == DragMode::TrimEnd)
    {
        processor.setTrimRange (processor.getTrimStartNorm(), 1.0f, true);
        repaint();
    }
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto inner = getInnerBounds();
    if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        if (zoom > 1.01f)
        {
            const float delta = (std::abs (wheel.deltaX) > 0.0f) ? -wheel.deltaX : -wheel.deltaY;
            const float span = 1.0f / zoom;
            viewStart += delta * span * 0.35f;
            clampPan();
            repaint();
        }
        return;
    }

    if (std::abs (wheel.deltaY) > 0.0f)
    {
        const float anchor = juce::jlimit (0.0f, 1.0f, (e.position.x - inner.getX()) / juce::jmax (1.0f, inner.getWidth()));
        const float factor = (wheel.deltaY > 0.0f) ? 1.25f : 0.8f;
        zoomBy (factor, anchor);
    }
}

void WaveformView::drawWaveSilhouette (juce::Graphics& g,
                                       const juce::Rectangle<float>& inner,
                                       const std::array<float, SwellRenderer::kNumWaveformPeaks>& peaks,
                                       juce::Colour fillColour) const
{
    const float midY = inner.getCentreY();
    const float halfH = inner.getHeight() * 0.44f;
    const int n = static_cast<int> (peaks.size());
    const float span = 1.0f / zoom;
    const float viewEnd = juce::jmin (1.0f, viewStart + span);

    const int startIdx = juce::jlimit (0, n - 1, static_cast<int> (std::floor (viewStart * static_cast<float> (n - 1))));
    const int endIdx = juce::jlimit (startIdx + 1, n - 1, static_cast<int> (std::ceil (viewEnd * static_cast<float> (n - 1))));
    const int numCols = juce::jmax (1, static_cast<int> (std::ceil (inner.getWidth())));

    juce::Path wave;
    wave.startNewSubPath (inner.getX(), midY);

    for (int col = 0; col <= numCols; ++col)
    {
        const float frac = static_cast<float> (col) / static_cast<float> (numCols);
        const float n0 = viewStart + frac * span;
        const float n1 = viewStart + (static_cast<float> (col + 1) / static_cast<float> (numCols)) * span;

        const int i0 = juce::jlimit (startIdx, endIdx, static_cast<int> (std::floor (n0 * static_cast<float> (n - 1))));
        const int i1 = juce::jlimit (i0, endIdx, static_cast<int> (std::ceil (n1 * static_cast<float> (n - 1))));

        float maxAmp = 0.0f;
        for (int i = i0; i <= i1; ++i)
            maxAmp = juce::jmax (maxAmp, peaks[static_cast<size_t> (i)]);

        const float x = inner.getX() + frac * inner.getWidth();
        wave.lineTo (x, midY - maxAmp * halfH);
    }

    for (int col = numCols; col >= 0; --col)
    {
        const float frac = static_cast<float> (col) / static_cast<float> (numCols);
        const float n0 = viewStart + frac * span;
        const float n1 = viewStart + (static_cast<float> (col + 1) / static_cast<float> (numCols)) * span;

        const int i0 = juce::jlimit (startIdx, endIdx, static_cast<int> (std::floor (n0 * static_cast<float> (n - 1))));
        const int i1 = juce::jlimit (i0, endIdx, static_cast<int> (std::ceil (n1 * static_cast<float> (n - 1))));

        float maxAmp = 0.0f;
        for (int i = i0; i <= i1; ++i)
            maxAmp = juce::jmax (maxAmp, peaks[static_cast<size_t> (i)]);

        const float x = inner.getX() + frac * inner.getWidth();
        wave.lineTo (x, midY + maxAmp * halfH);
    }

    wave.closeSubPath();
    g.setColour (fillColour);
    g.fillPath (wave);
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto panel = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (PreVerbTheme::bgPanel);
    g.fillRoundedRectangle (panel, 4.0f);
    g.setColour (PreVerbTheme::borderSubtle);
    g.drawRoundedRectangle (panel, 4.0f, 1.0f);

    const auto inner = getInnerBounds();
    const float midY = inner.getCentreY();

    // Horizontal zero-crossing line.
    g.setColour (PreVerbTheme::borderSubtle);
    g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());

    const auto st = processor.getPluginState();

    // Vertical beat-subdivision grid markers mapped through zoom/pan viewport (Swell view).
    if (viewMode == WaveformViewMode::Swell)
    {
        const int subdivs = subdivisionsForLengthIndex (processor.getActiveLengthIndex());
        g.setColour (PreVerbTheme::borderSubtle);
        for (int i = 1; i < subdivs; ++i)
        {
            const float norm = static_cast<float> (i) / static_cast<float> (subdivs);
            const float gx = normToX (norm, inner);
            if (gx >= inner.getX() && gx <= inner.getRight())
                g.drawVerticalLine (static_cast<int> (std::llround (gx)), inner.getY(), inner.getBottom());
        }
    }

    if (st == PluginState::Idle && viewMode == WaveformViewMode::Swell)
    {
        g.setFont (lookAndFeel.getMediumFont (11.0f).withExtraKerningFactor (0.04f));
        g.setColour (PreVerbTheme::textMuted);
        g.drawText ("CLICK ARM AND PLAY VOCAL TO CAPTURE", inner, juce::Justification::centred, false);
        return;
    }

    if (st == PluginState::Armed)
    {
        const float peak = juce::jlimit (0.0f, 1.0f, processor.getLiveInputPeak());
        const auto meterRect = inner.withSizeKeepingCentre (inner.getWidth() * 0.7f, 8.0f).translated (0.0f, -10.0f);

        g.setColour (PreVerbTheme::bgBase);
        g.fillRoundedRectangle (meterRect, 2.0f);
        g.setColour (PreVerbTheme::borderControl);
        g.drawRoundedRectangle (meterRect, 2.0f, 1.0f);

        if (peak > 0.001f)
        {
            const float normDb = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 60.0f) / 60.0f);
            g.setColour (PreVerbTheme::accentSignal);
            g.fillRoundedRectangle (meterRect.withWidth (meterRect.getWidth() * normDb), 2.0f);
        }

        const float threshDb = juce::jlimit (-60.0f, -6.0f, processor.getThresholdDb());
        const float threshNorm = juce::jlimit (0.0f, 1.0f, (threshDb + 60.0f) / 60.0f);
        const float threshX = meterRect.getX() + meterRect.getWidth() * threshNorm;
        g.setColour (PreVerbTheme::textPrimary);
        g.drawVerticalLine (static_cast<int> (std::llround (threshX)), meterRect.getY() - 3.0f, meterRect.getBottom() + 3.0f);

        g.setFont (lookAndFeel.getMediumFont (10.0f).withExtraKerningFactor (0.04f));
        g.setColour (PreVerbTheme::textMuted);
        const auto threshText = "LISTENING FOR VOCAL (" + juce::String (static_cast<int> (std::llround (threshDb))) + " dBFS THRESHOLD)";
        g.drawText (threshText,
                    inner.translated (0.0f, 14.0f),
                    juce::Justification::centred,
                    false);
        return;
    }

    if (viewMode == WaveformViewMode::Raw && processor.hasCachedDrySlice())
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (inner.toNearestInt());

        drawWaveSilhouette (g, inner, processor.getRawWaveformPeaks(), PreVerbTheme::textPrimary);

        g.setColour (PreVerbTheme::bgBase.withAlpha (0.45f));
        g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());

        // Dim trimmed-out regions outside [trimStart, trimEnd].
        const float sx = normToX (processor.getTrimStartNorm(), inner);
        const float ex = normToX (processor.getTrimEndNorm(), inner);

        g.setColour (PreVerbTheme::bgBase.withAlpha (0.68f));
        if (sx > inner.getX())
            g.fillRect (inner.getX(), inner.getY(), juce::jmin (inner.getRight(), sx) - inner.getX(), inner.getHeight());
        if (ex < inner.getRight())
            g.fillRect (juce::jmax (inner.getX(), ex), inner.getY(), inner.getRight() - juce::jmax (inner.getX(), ex), inner.getHeight());

        // Draw Start (S) and End (E) trim handles.
        auto drawHandle = [&] (float x, const juce::String& tag, bool alignLeft)
        {
            if (x < inner.getX() - 2.0f || x > inner.getRight() + 2.0f)
                return;

            g.setColour (PreVerbTheme::accentSignal);
            g.fillRect (x - 1.0f, inner.getY(), 2.0f, inner.getHeight());

            const float tabW = 14.0f;
            const float tabH = 16.0f;
            const float tabX = alignLeft ? x : (x - tabW);
            const juce::Rectangle<float> tab (tabX, inner.getY(), tabW, tabH);
            g.fillRoundedRectangle (tab, 2.0f);

            g.setFont (lookAndFeel.getSemiBoldFont (10.0f));
            g.setColour (PreVerbTheme::bgBase);
            g.drawText (tag, tab, juce::Justification::centred, false);
        };

        drawHandle (sx, "S", true);
        drawHandle (ex, "E", false);
    }
    else if (st == PluginState::Processing)
    {
        g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.04f));
        g.setColour (PreVerbTheme::textPrimary);
        g.drawText ("RENDERING REVERSE SWELL...", inner, juce::Justification::centred, false);
    }
    else if (st == PluginState::Ready)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (inner.toNearestInt());

        drawWaveSilhouette (g, inner, processor.getWaveformPeaks(), PreVerbTheme::accentSignal);

        g.setColour (PreVerbTheme::bgBase.withAlpha (0.45f));
        g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());
    }
    else if (st == PluginState::Error)
    {
        g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.02f));
        g.setColour (PreVerbTheme::stateDanger);
        const auto msg = processor.getErrorMessage();
        g.drawFittedText (msg.isNotEmpty() ? msg : "CAPTURE FAILED. PLEASE RE-ARM.",
                          inner.toNearestInt().reduced (12, 0),
                          juce::Justification::centred,
                          3);
    }
    else
    {
        g.setFont (lookAndFeel.getMediumFont (11.0f).withExtraKerningFactor (0.04f));
        g.setColour (PreVerbTheme::textMuted);
        g.drawText ("CLICK ARM AND PLAY VOCAL TO CAPTURE", inner, juce::Justification::centred, false);
    }

    // Real-time playhead cursor during PLAY (in SWELL view) and RAW (in RAW view).
    const float progress = processor.getPreviewProgressNorm();
    const auto pMode = processor.getActivePreviewMode();
    const bool showPlayhead = (progress >= 0.0f)
                              && ((viewMode == WaveformViewMode::Swell && pMode == PreviewMode::Swell)
                                  || (viewMode == WaveformViewMode::Raw && pMode == PreviewMode::Raw));
    if (showPlayhead)
    {
        const float px = normToX (progress, inner);
        if (px >= inner.getX() && px <= inner.getRight())
        {
            g.setColour (PreVerbTheme::textPrimary);
            g.fillRect (px - 0.75f, inner.getY(), 1.5f, inner.getHeight());
        }
    }

    // Subtle horizontal viewport scrollbar indicator when zoomed in (> 1.0x).
    if (zoom > 1.01f)
    {
        const auto track = juce::Rectangle<float> (inner.getX(), getHeight() - 5.0f, inner.getWidth(), 3.0f);
        g.setColour (PreVerbTheme::borderSubtle);
        g.fillRect (track);

        const float span = 1.0f / zoom;
        const auto thumb = juce::Rectangle<float> (track.getX() + viewStart * track.getWidth(),
                                                   track.getY(),
                                                   span * track.getWidth(),
                                                   track.getHeight());
        g.setColour (PreVerbTheme::borderControl);
        g.fillRect (thumb);
    }
}

// =============================================================================
PreVerbAudioProcessorEditor::PreVerbAudioProcessorEditor (PreVerbAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      waveformView (p, lookAndFeel),
      dragWavButton (p)
{
    setLookAndFeel (&lookAndFeel);
    setResizable (false, false);

    // Waveform toolbar controls (flat 28px height)
    viewSwellButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    viewSwellButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::stateReady);
    viewSwellButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    viewSwellButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    viewSwellButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    viewSwellButton.setTooltip ("EN: Show rendered reverse reverb swell waveform.\nID: Tampilkan bentuk gelombang efek reverse reverb swell.");
    viewSwellButton.onClick = [this]
    {
        waveformView.setViewMode (WaveformViewMode::Swell);
        updateControlStates();
        repaint (toolbarBounds);
    };
    addAndMakeVisible (viewSwellButton);

    viewRawButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    viewRawButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::stateReady);
    viewRawButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    viewRawButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    viewRawButton.setTooltip ("EN: Show raw dry capture with draggable S/E trim handles.\nID: Tampilkan rekaman mentah dengan handle trim S/E yang bisa digeser.");
    viewRawButton.onClick = [this]
    {
        waveformView.setViewMode (WaveformViewMode::Raw);
        updateControlStates();
        repaint (toolbarBounds);
    };
    addAndMakeVisible (viewRawButton);

    zoomOutButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    zoomOutButton.setTooltip ("EN: Zoom out waveform view.\nID: Perkecil tampilan waveform.");
    zoomOutButton.onClick = [this]
    {
        waveformView.zoomBy (0.75f, 0.5f);
        updateControlStates();
        repaint (toolbarBounds);
    };
    addAndMakeVisible (zoomOutButton);

    zoomInButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    zoomInButton.setTooltip ("EN: Zoom in waveform view (or use mouse wheel).\nID: Perbesar tampilan waveform (atau gunakan scroll mouse).");
    zoomInButton.onClick = [this]
    {
        waveformView.zoomBy (1.35f, 0.5f);
        updateControlStates();
        repaint (toolbarBounds);
    };
    addAndMakeVisible (zoomInButton);

    zoomResetButton.setTooltip ("EN: Reset waveform zoom and pan to 1.0x.\nID: Kembalikan zoom dan posisi waveform ke 1.0x.");
    zoomResetButton.onClick = [this]
    {
        waveformView.resetZoom();
        updateControlStates();
        repaint (toolbarBounds);
    };
    addAndMakeVisible (zoomResetButton);

    waveformView.setTooltip ("EN: Scroll to zoom (1.0x-16.0x). Drag to pan when zoomed. In RAW view, drag S/E handles to trim (double-click to reset).\nID: Scroll untuk zoom (1.0x-16.0x). Geser untuk pan saat zoom. Di mode RAW, geser handle S/E untuk potong (klik ganda untuk reset).");
    addAndMakeVisible (waveformView);

    // Control strip action buttons (all 44px tall, explicit tab order 1..5)
    armButton.setClickingTogglesState (false);
    armButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    armButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    armButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    armButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    armButton.setWantsKeyboardFocus (true);
    armButton.setExplicitFocusOrder (1);
    armButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    armButton.setTooltip ("EN: Arm auto-capture; starts recording when input crosses THRESH.\nID: Siagakan rekam otomatis; mulai merekam saat sinyal melewati batas THRESH.");
    armButton.onClick = [this]
    {
        processor.toggleArm();
        updateControlStates();
        repaint();
    };
    addAndMakeVisible (armButton);

    nowButton.setClickingTogglesState (false);
    nowButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    nowButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    nowButton.setWantsKeyboardFocus (true);
    nowButton.setExplicitFocusOrder (2);
    nowButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    nowButton.setTooltip ("EN: Capture immediately without waiting for threshold crossing.\nID: Rekam langsung sekarang tanpa menunggu sinyal melewati threshold.");
    nowButton.onClick = [this]
    {
        processor.triggerManualCaptureNow();
        updateControlStates();
        repaint();
    };
    addAndMakeVisible (nowButton);

    playButton.setClickingTogglesState (false);
    playButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    playButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    playButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    playButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    playButton.setWantsKeyboardFocus (true);
    playButton.setExplicitFocusOrder (3);
    playButton.setTooltip ("EN: Audition the rendered reverse reverb swell.\nID: Dengarkan hasil efek reverse reverb swell.");
    playButton.onClick = [this]
    {
        processor.triggerPreviewSwell();
        updateControlStates();
    };
    addAndMakeVisible (playButton);

    rawPlayButton.setClickingTogglesState (false);
    rawPlayButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    rawPlayButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::stateReady);
    rawPlayButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    rawPlayButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    rawPlayButton.setWantsKeyboardFocus (true);
    rawPlayButton.setExplicitFocusOrder (4);
    rawPlayButton.setTooltip ("EN: Audition the trimmed dry recording without effects.\nID: Dengarkan potongan rekaman asli tanpa efek.");
    rawPlayButton.onClick = [this]
    {
        processor.triggerPreviewRaw();
        updateControlStates();
    };
    addAndMakeVisible (rawPlayButton);

    dragWavButton.setClickingTogglesState (false);
    dragWavButton.setWantsKeyboardFocus (true);
    dragWavButton.setExplicitFocusOrder (5);
    dragWavButton.setTooltip ("EN: Drag the rendered 32-bit float WAV directly onto the FL Studio Playlist.\nID: Seret file WAV 32-bit float hasil render langsung ke Playlist FL Studio.");
    addAndMakeVisible (dragWavButton);

    // 8 rotary knobs (focus order 6..13)
    auto& apvts = processor.getAPVTS();

    sliceKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "SLICE", apvts, PreVerbAudioProcessor::kParamSliceMs,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " ms"; }, 6,
        "EN: Capture duration after trigger (150-800 ms).\nID: Durasi rekaman setelah pemicu (150-800 ms).");

    threshKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "THRESH", apvts, PreVerbAudioProcessor::kParamThreshDb,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " dB"; }, 7,
        "EN: Input level threshold to trigger auto-capture (-60 to -6 dB).\nID: Batas level input untuk memicu rekam otomatis (-60 sampai -6 dB).");

    lengthKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "LENGTH", apvts, PreVerbAudioProcessor::kParamLength,
        [] (double v) { return formatLengthChoice (v); }, 8,
        "EN: Output swell duration synced to host BPM.\nID: Panjang hasil efek swell sesuai BPM FL Studio.");

    sizeKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "SIZE", apvts, PreVerbAudioProcessor::kParamSize,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + "%"; }, 9,
        "EN: Reverb room size and tail sustain (0-100%).\nID: Ukuran ruang reverb dan panjang ekor gema (0-100%).");

    hpfKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "HPF", apvts, PreVerbAudioProcessor::kParamHpfHz,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " Hz"; }, 10,
        "EN: High-pass filter to cut low-end mud (20-1000 Hz).\nID: Filter low-cut untuk membersihkan suara bass yang keruh (20-1000 Hz).");

    lpfKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "LPF", apvts, PreVerbAudioProcessor::kParamLpfHz,
        [] (double v)
        {
            if (v >= 1000.0)
                return juce::String (v / 1000.0, 1) + " kHz";
            return juce::String (static_cast<int> (std::llround (v))) + " Hz";
        }, 11,
        "EN: Low-pass filter to tame harsh highs (1-20 kHz).\nID: Filter high-cut untuk meredam frekuensi tinggi yang tajam (1-20 kHz).");

    curveKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "CURVE", apvts, PreVerbAudioProcessor::kParamCurve,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v * 100.0))) + "%"; }, 12,
        "EN: Swell start shape: 0% rises early (full bar), 100% rushes late.\nID: Bentuk mulai efek: 0% naik lebih awal (penuh 1 bar), 100% naik di akhir.");

    outKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "OUT", apvts, PreVerbAudioProcessor::kParamOutputDb,
        [] (double v) { return juce::String (v, 1) + " dB"; }, 13,
        "EN: Output volume trim to prevent over 0 dB (-24.0 to 0.0 dB).\nID: Pengatur volume output agar tidak over 0 dB (-24.0 sampai 0.0 dB).");

    addAndMakeVisible (*sliceKnob);
    addAndMakeVisible (*threshKnob);
    addAndMakeVisible (*lengthKnob);
    addAndMakeVisible (*sizeKnob);
    addAndMakeVisible (*hpfKnob);
    addAndMakeVisible (*lpfKnob);
    addAndMakeVisible (*curveKnob);
    addAndMakeVisible (*outKnob);

    updateControlStates();
    setSize (kWindowWidth, kWindowHeight);
    startTimerHz (30);
}

PreVerbAudioProcessorEditor::~PreVerbAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PreVerbAudioProcessorEditor::resized()
{
    // Exact 640x368 layout: 16 + 36 + 10 + 28 + 6 + 148 + 12 + 96 + 16 = 368 px
    auto bounds = getLocalBounds().reduced (16);
    topBarBounds = bounds.removeFromTop (36);
    bounds.removeFromTop (10);
    toolbarBounds = bounds.removeFromTop (28);
    bounds.removeFromTop (6);
    waveformBounds = bounds.removeFromTop (148);
    bounds.removeFromTop (12);
    controlStripBounds = bounds.removeFromTop (96);

    // Waveform Toolbar (608x28)
    auto tb = toolbarBounds;
    viewSwellButton.setBounds (tb.removeFromLeft (64));
    tb.removeFromLeft (6);
    viewRawButton.setBounds (tb.removeFromLeft (56));
    tb.removeFromLeft (10);
    durationReadoutBounds = tb.removeFromLeft (140);

    zoomResetButton.setBounds (tb.removeFromRight (48));
    tb.removeFromRight (6);
    zoomInButton.setBounds (tb.removeFromRight (28));
    zoomReadoutBounds = tb.removeFromRight (42);
    zoomOutButton.setBounds (tb.removeFromRight (28));

    waveformView.setBounds (waveformBounds);

    // Control Strip: left action group 212px + 12px gap + right knob group 504px = 728px
    auto strip = controlStripBounds;
    auto actionArea = strip.removeFromLeft (212);
    strip.removeFromLeft (12);
    auto knobArea = strip;

    auto topRow = actionArea.removeFromTop (44);
    armButton.setBounds (topRow.removeFromLeft (142));
    topRow.removeFromLeft (6);
    nowButton.setBounds (topRow.removeFromLeft (64));

    actionArea.removeFromTop (8);
    auto bottomRow = actionArea.removeFromTop (44);
    playButton.setBounds (bottomRow.removeFromLeft (64));
    bottomRow.removeFromLeft (6);
    rawPlayButton.setBounds (bottomRow.removeFromLeft (56));
    bottomRow.removeFromLeft (6);
    dragWavButton.setBounds (bottomRow.removeFromLeft (80));

    constexpr int knobSlotWidth = 63; // 8 * 63 = 504px
    if (sliceKnob != nullptr)  sliceKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (threshKnob != nullptr) threshKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (lengthKnob != nullptr) lengthKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (sizeKnob != nullptr)   sizeKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (hpfKnob != nullptr)    hpfKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (lpfKnob != nullptr)    lpfKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (curveKnob != nullptr)  curveKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
    if (outKnob != nullptr)    outKnob->setBounds (knobArea.removeFromLeft (knobSlotWidth));
}

void PreVerbAudioProcessorEditor::timerCallback()
{
    const auto st = processor.getPluginState();
    const int renderGen = processor.getActiveRenderGeneration();
    const int rawGen = processor.getActiveRawGeneration();
    const int bpmRounded = static_cast<int> (std::llround (processor.getHostBpm()));
    const bool isFallback = processor.isUsingFallbackBpm();
    const int lengthIdx = processor.getActiveLengthIndex();
    const bool hotWarn = processor.hasHotInputWarning();
    const auto pMode = processor.getActivePreviewMode();

    const bool stateChanged = (st != lastState);
    const bool topBarDirty = stateChanged || (bpmRounded != lastBpmRounded) || (isFallback != lastFallbackBpm);
    const bool toolbarDirty = stateChanged || (lengthIdx != lastLengthIdx) || (hotWarn != lastHotWarning) || (rawGen != lastRawGen);
    const bool waveDirty = (st == PluginState::Armed)
                           || (pMode != PreviewMode::None)
                           || (pMode != lastPreviewMode)
                           || stateChanged
                           || (renderGen != lastRenderGen)
                           || (rawGen != lastRawGen)
                           || (lengthIdx != lastLengthIdx);

    if (topBarDirty || toolbarDirty || waveDirty || (pMode != lastPreviewMode))
        updateControlStates();

    if (topBarDirty)
        repaint (topBarBounds);
    if (toolbarDirty)
        repaint (toolbarBounds);
    if (waveDirty)
        waveformView.repaint();

    lastState = st;
    lastRenderGen = renderGen;
    lastRawGen = rawGen;
    lastBpmRounded = bpmRounded;
    lastFallbackBpm = isFallback;
    lastLengthIdx = lengthIdx;
    lastHotWarning = hotWarn;
    lastPreviewMode = pMode;
}

void PreVerbAudioProcessorEditor::updateControlStates()
{
    const auto st = processor.getPluginState();
    const bool isProcessing = (st == PluginState::Processing);
    const bool isArmed = (st == PluginState::Armed);
    const bool isReady = (st == PluginState::Ready);
    const bool hasRaw = processor.hasCachedDrySlice();
    const auto mode = processor.getActivePreviewMode();

    // Waveform toolbar toggles
    const bool isRawView = (waveformView.getViewMode() == WaveformViewMode::Raw);
    viewSwellButton.setToggleState (! isRawView, juce::dontSendNotification);
    viewRawButton.setEnabled (hasRaw);
    viewRawButton.setToggleState (isRawView && hasRaw, juce::dontSendNotification);
    viewRawButton.setMouseCursor (hasRaw ? juce::MouseCursor::PointingHandCursor
                                         : juce::MouseCursor::NormalCursor);

    const bool isZoomed = (waveformView.getZoom() > 1.01f);
    zoomResetButton.setEnabled (isZoomed);
    zoomResetButton.setMouseCursor (isZoomed ? juce::MouseCursor::PointingHandCursor
                                             : juce::MouseCursor::NormalCursor);

    // Control strip buttons
    armButton.setEnabled (! isProcessing);
    armButton.setToggleState (isArmed, juce::dontSendNotification);
    armButton.setButtonText (isArmed ? "ARMED" : "ARM");
    armButton.setMouseCursor (armButton.isEnabled() ? juce::MouseCursor::PointingHandCursor
                                                    : juce::MouseCursor::NormalCursor);

    nowButton.setEnabled (! isProcessing);
    nowButton.setMouseCursor (nowButton.isEnabled() ? juce::MouseCursor::PointingHandCursor
                                                    : juce::MouseCursor::NormalCursor);

    const bool playingSwell = (mode == PreviewMode::Swell);
    playButton.setEnabled (isReady);
    playButton.setToggleState (playingSwell, juce::dontSendNotification);
    playButton.setButtonText (playingSwell ? "STOP" : "PLAY");
    playButton.setMouseCursor (isReady ? juce::MouseCursor::PointingHandCursor
                                       : juce::MouseCursor::NormalCursor);

    const bool playingRaw = (mode == PreviewMode::Raw);
    rawPlayButton.setEnabled (hasRaw);
    rawPlayButton.setToggleState (playingRaw, juce::dontSendNotification);
    rawPlayButton.setButtonText (playingRaw ? "STOP" : "RAW");
    rawPlayButton.setMouseCursor (hasRaw ? juce::MouseCursor::PointingHandCursor
                                         : juce::MouseCursor::NormalCursor);

    dragWavButton.setEnabled (isReady);
    if (isReady)
    {
        dragWavButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::stateReady);
        dragWavButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::bgBase);
        dragWavButton.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    else
    {
        dragWavButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
        dragWavButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textMuted);
        dragWavButton.setMouseCursor (juce::MouseCursor::NormalCursor);
    }
}

void PreVerbAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (PreVerbTheme::bgBase);
    drawTopBar (g, topBarBounds);
    drawToolbarReadouts (g);
}

void PreVerbAudioProcessorEditor::drawTopBar (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setFont (lookAndFeel.getSemiBoldFont (16.0f).withExtraKerningFactor (0.06f));
    g.setColour (PreVerbTheme::textPrimary);
    g.drawText ("PREVERB", area.withWidth (160), juce::Justification::centredLeft, false);

    const auto st = processor.getPluginState();
    juce::Colour dotCol = PreVerbTheme::textMuted;
    juce::String statusText = "IDLE";

    switch (st)
    {
        case PluginState::Idle:       dotCol = PreVerbTheme::textMuted;    statusText = "IDLE"; break;
        case PluginState::Armed:      dotCol = PreVerbTheme::accentSignal; statusText = "ARMED"; break;
        case PluginState::Processing: dotCol = PreVerbTheme::accentSignal; statusText = "PROCESSING"; break;
        case PluginState::Ready:      dotCol = PreVerbTheme::stateReady;   statusText = "READY"; break;
        case PluginState::Error:      dotCol = PreVerbTheme::stateDanger;  statusText = "ERROR"; break;
    }

    auto rightArea = area;
    auto statusBox = rightArea.removeFromRight (108);
    g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.04f));
    const int textW = static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), statusText)));
    const int totalStatusW = 6 + 6 + textW;
    const int startX = statusBox.getRight() - totalStatusW;
    const float dotY = static_cast<float> (statusBox.getCentreY()) - 3.0f;

    g.setColour (dotCol);
    g.fillEllipse (static_cast<float> (startX), dotY, 6.0f, 6.0f);

    g.setColour (st == PluginState::Error ? PreVerbTheme::stateDanger : PreVerbTheme::textPrimary);
    g.drawText (statusText,
                juce::Rectangle<int> (startX + 12, statusBox.getY(), textW + 4, statusBox.getHeight()),
                juce::Justification::centredLeft,
                false);

    const double bpm = processor.getHostBpm();
    const bool isFallback = processor.isUsingFallbackBpm();
    const juce::String bpmText = juce::String (static_cast<int> (std::llround (bpm)))
                                 + (isFallback ? " BPM (Fallback)" : " BPM");

    g.setFont (lookAndFeel.getSemiBoldFont (12.0f));
    const int bpmW = juce::jmax (76, static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), bpmText))) + 20);
    rightArea.removeFromRight (12);
    auto bpmBox = rightArea.removeFromRight (bpmW).withSizeKeepingCentre (bpmW, 26).toFloat();

    g.setColour (PreVerbTheme::bgPanel);
    g.fillRoundedRectangle (bpmBox, 3.0f);
    g.setColour (PreVerbTheme::borderControl);
    g.drawRoundedRectangle (bpmBox, 3.0f, 1.0f);
    g.setColour (PreVerbTheme::textPrimary);
    g.drawText (bpmText, bpmBox, juce::Justification::centred, false);
}

void PreVerbAudioProcessorEditor::drawToolbarReadouts (juce::Graphics& g)
{
    // Duration / Trim info readout (tabular, muted)
    g.setFont (lookAndFeel.getMediumFont (10.0f));
    g.setColour (PreVerbTheme::textMuted);

    juce::String infoText;
    if (waveformView.getViewMode() == WaveformViewMode::Raw && processor.hasCachedDrySlice())
    {
        const double totalMs = processor.getCachedDryDurationMs();
        const double trimmedMs = totalMs * static_cast<double> (processor.getTrimEndNorm() - processor.getTrimStartNorm());
        infoText = "TRIM: " + juce::String (static_cast<int> (std::llround (trimmedMs))) + " ms";
    }
    else if (processor.getPluginState() == PluginState::Ready)
    {
        infoText = "LEN: " + formatLengthChoice (processor.getActiveLengthIndex());
    }

    if (infoText.isNotEmpty())
    {
        g.drawText (infoText, durationReadoutBounds, juce::Justification::centredLeft, false);

        if (processor.hasHotInputWarning() && processor.getPluginState() == PluginState::Ready)
        {
            const int infoW = static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), infoText))) + 8;
            auto warnBounds = durationReadoutBounds.withTrimmedLeft (infoW);
            g.setColour (PreVerbTheme::stateDanger);
            g.drawText ("HOT IN", warnBounds, juce::Justification::centredLeft, false);
        }
    }

    // Zoom factor readout (1.0x .. 16.0x)
    g.setFont (lookAndFeel.getSemiBoldFont (11.0f));
    g.setColour (PreVerbTheme::textPrimary);
    g.drawText (juce::String (waveformView.getZoom(), 1) + "x",
                zoomReadoutBounds,
                juce::Justification::centred,
                false);
}
