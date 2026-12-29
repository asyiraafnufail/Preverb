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

    bool isSupportedAudioExtension (const juce::String& filePath)
    {
        const auto ext = juce::File (filePath).getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".aiff" || ext == ".aif" || ext == ".ogg";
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

void WaveformView::setViewStart (float newStart)
{
    viewStart = newStart;
    clampPan();
    repaint();
    if (onViewportChanged)
        onViewportChanged();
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
    if (onViewportChanged)
        onViewportChanged();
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
    if (onViewportChanged)
        onViewportChanged();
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

bool WaveformView::hitTestBlockEdge (const juce::Point<float>& pos,
                                     const juce::Rectangle<float>& inner,
                                     int& outBlockIdx,
                                     DragMode& outEdge) const
{
    if (viewMode == WaveformViewMode::Swell || ! processor.hasCachedDrySlice())
        return false;

    const auto blocks = processor.getBlocks();
    constexpr float hitHalfWidth = 7.0f;
    float bestDist = hitHalfWidth + 1.0f;
    int bestIdx = -1;
    DragMode bestMode = DragMode::None;

    for (int i = 0; i < static_cast<int> (blocks.size()); ++i)
    {
        const float sx = normToX (blocks[static_cast<size_t> (i)].startNorm, inner);
        const float ex = normToX (blocks[static_cast<size_t> (i)].endNorm, inner);
        const float ds = std::abs (pos.x - sx);
        const float de = std::abs (pos.x - ex);
        if (ds <= hitHalfWidth && ds < bestDist)
        {
            bestDist = ds;
            bestIdx = i;
            bestMode = DragMode::ResizeStart;
        }
        if (de <= hitHalfWidth && de < bestDist)
        {
            bestDist = de;
            bestIdx = i;
            bestMode = DragMode::ResizeEnd;
        }
    }

    if (bestIdx >= 0)
    {
        outBlockIdx = bestIdx;
        outEdge = bestMode;
        return true;
    }
    return false;
}

int WaveformView::hitTestBlockBody (const juce::Point<float>& pos, const juce::Rectangle<float>& inner) const
{
    const auto blocks = processor.getBlocks();
    const float n = xToNorm (pos.x, inner);
    for (int i = static_cast<int> (blocks.size()) - 1; i >= 0; --i)
    {
        const auto& b = blocks[static_cast<size_t> (i)];
        if (n >= b.startNorm && n <= b.endNorm)
            return i;
    }
    return -1;
}

bool WaveformView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (isSupportedAudioExtension (f))
            return true;
    }
    return false;
}

void WaveformView::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragHover = true;
    repaint();
}

void WaveformView::fileDragExit (const juce::StringArray&)
{
    fileDragHover = false;
    repaint();
}

void WaveformView::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragHover = false;
    for (const auto& f : files)
    {
        if (isSupportedAudioExtension (f))
        {
            if (processor.loadAudioFile (juce::File (f)))
            {
                viewMode = WaveformViewMode::Mix;
                resetZoom();
                if (onFileLoaded)
                    onFileLoaded();
            }
            break;
        }
    }
    repaint();
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    int hitIdx = -1;
    DragMode hitEdge = DragMode::None;

    if (hitTestBlockEdge (e.position, inner, hitIdx, hitEdge))
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (viewMode != WaveformViewMode::Swell && processor.hasCachedDrySlice() && inner.contains (e.position))
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    else if (zoom > 1.01f && inner.contains (e.position))
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();

    // Right-click on a block deletes it (undoable).
    if (e.mods.isRightButtonDown())
    {
        if (viewMode != WaveformViewMode::Swell && processor.hasCachedDrySlice())
        {
            const int bodyIdx = hitTestBlockBody (e.position, inner);
            if (bodyIdx >= 0)
            {
                processor.removeBlock (bodyIdx);
                if (onBlocksChanged)
                    onBlocksChanged();
                repaint();
            }
        }
        return;
    }

    // Middle-click or Alt+Left drags pan when zoomed in.
    if ((e.mods.isMiddleButtonDown() || e.mods.isAltDown()) && zoom > 1.01f)
    {
        dragMode = DragMode::Pan;
        panDragStartViewStart = viewStart;
        panDragStartX = e.position.x;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    // 1. Check block edge resize handle.
    int hitIdx = -1;
    DragMode hitEdge = DragMode::None;
    if (hitTestBlockEdge (e.position, inner, hitIdx, hitEdge))
    {
        dragMode = hitEdge;
        activeDragBlockIdx = hitIdx;
        processor.setSelectedBlockIndex (hitIdx);
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        repaint();
        return;
    }

    // 2. Left-drag on waveform in MIX or RAW view draws a new block (or selects existing block on click).
    if (viewMode != WaveformViewMode::Swell && processor.hasCachedDrySlice() && inner.contains (e.position))
    {
        const int bodyIdx = hitTestBlockBody (e.position, inner);
        if (bodyIdx >= 0)
            processor.setSelectedBlockIndex (bodyIdx);

        dragMode = DragMode::DrawNewBlock;
        drawAnchorNorm = juce::jlimit (0.0f, 1.0f, xToNorm (e.position.x, inner));
        drawCurrentNorm = drawAnchorNorm;
        repaint();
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

    if (dragMode == DragMode::ResizeStart || dragMode == DragMode::ResizeEnd)
    {
        const auto blocks = processor.getBlocks();
        if (activeDragBlockIdx >= 0 && activeDragBlockIdx < static_cast<int> (blocks.size()))
        {
            const float n = juce::jlimit (0.0f, 1.0f, xToNorm (e.position.x, inner));
            auto b = blocks[static_cast<size_t> (activeDragBlockIdx)];
            if (dragMode == DragMode::ResizeStart)
                b.startNorm = juce::jmin (n, b.endNorm - PreVerbAudioProcessor::kMinBlockSpan);
            else
                b.endNorm = juce::jmax (n, b.startNorm + PreVerbAudioProcessor::kMinBlockSpan);

            processor.updateBlock (activeDragBlockIdx, b.startNorm, b.endNorm, false);
            repaint();
        }
    }
    else if (dragMode == DragMode::DrawNewBlock)
    {
        drawCurrentNorm = juce::jlimit (0.0f, 1.0f, xToNorm (e.position.x, inner));
        repaint();
    }
    else if (dragMode == DragMode::Pan && inner.getWidth() > 0.0f)
    {
        const float dx = e.position.x - panDragStartX;
        const float span = 1.0f / zoom;
        setViewStart (panDragStartViewStart - (dx / inner.getWidth()) * span);
    }
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::ResizeStart || dragMode == DragMode::ResizeEnd)
    {
        const auto blocks = processor.getBlocks();
        if (activeDragBlockIdx >= 0 && activeDragBlockIdx < static_cast<int> (blocks.size()))
        {
            const auto& b = blocks[static_cast<size_t> (activeDragBlockIdx)];
            processor.updateBlock (activeDragBlockIdx, b.startNorm, b.endNorm, true);
            if (onBlocksChanged)
                onBlocksChanged();
        }
    }
    else if (dragMode == DragMode::DrawNewBlock)
    {
        const float span = std::abs (drawCurrentNorm - drawAnchorNorm);
        if (span >= PreVerbAudioProcessor::kMinBlockSpan)
        {
            processor.addBlock (drawAnchorNorm, drawCurrentNorm);
            if (onBlocksChanged)
                onBlocksChanged();
        }
    }

    dragMode = DragMode::None;
    activeDragBlockIdx = -1;
    repaint();
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto inner = getInnerBounds();
    int hitIdx = -1;
    DragMode hitEdge = DragMode::None;
    if (hitTestBlockEdge (e.position, inner, hitIdx, hitEdge))
    {
        if (! processor.isTimelineMode() && hitIdx == 0)
        {
            const auto blocks = processor.getBlocks();
            if (! blocks.empty())
            {
                auto b = blocks[0];
                if (hitEdge == DragMode::ResizeStart) b.startNorm = 0.0f;
                if (hitEdge == DragMode::ResizeEnd)   b.endNorm = 1.0f;
                processor.updateBlock (0, b.startNorm, b.endNorm, true);
                if (onBlocksChanged)
                    onBlocksChanged();
                repaint();
            }
        }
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
            setViewStart (viewStart + delta * span * 0.35f);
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
    g.setColour (fileDragHover ? PreVerbTheme::accentSignal : PreVerbTheme::borderSubtle);
    g.drawRoundedRectangle (panel, 4.0f, fileDragHover ? 2.0f : 1.0f);

    const auto inner = getInnerBounds();
    const float midY = inner.getCentreY();

    // Horizontal zero-crossing line.
    g.setColour (PreVerbTheme::borderSubtle);
    g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());

    const auto st = processor.getPluginState();

    // Vertical beat-subdivision grid markers (single-clip SWELL view).
    if (viewMode == WaveformViewMode::Swell && ! processor.isTimelineMode())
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

    // 1. Live Long Recording view.
    if (st == PluginState::Recording)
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

        g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.04f));
        g.setColour (PreVerbTheme::textPrimary);
        const auto recText = "RECORDING AUDIO... " + juce::String (processor.getLongRecordSeconds(), 1) + " s (CLICK REC TO STOP)";
        g.drawText (recText, inner.translated (0.0f, 14.0f), juce::Justification::centred, false);
        return;
    }

    // 2. Armed threshold view.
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
        g.drawText (threshText, inner.translated (0.0f, 14.0f), juce::Justification::centred, false);
        return;
    }

    // 3. Empty state (no source audio loaded yet).
    if (! processor.hasCachedDrySlice())
    {
        if (st == PluginState::Error)
        {
            g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.02f));
            g.setColour (PreVerbTheme::stateDanger);
            const auto msg = processor.getErrorMessage();
            g.drawFittedText (msg.isNotEmpty() ? msg : "CAPTURE FAILED. PLEASE RETRY.",
                              inner.toNearestInt().reduced (12, 0),
                              juce::Justification::centred,
                              3);
        }
        else
        {
            g.setFont (lookAndFeel.getMediumFont (11.0f).withExtraKerningFactor (0.04f));
            g.setColour (PreVerbTheme::textMuted);
            g.drawText ("DROP WAV/MP3 FILE HERE, CLICK REC FOR LONG AUDIO, OR ARM TO AUTO-CAPTURE",
                        inner,
                        juce::Justification::centred,
                        false);
        }
        return;
    }

    // 4. Waveform Rendering (MIX, SWELL, or RAW).
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (inner.toNearestInt());

        const auto blocks = processor.getBlocks();
        const int selIdx = processor.getSelectedBlockIndex();
        const bool isTimeline = processor.isTimelineMode();

        if (viewMode == WaveformViewMode::Swell)
        {
            if (st == PluginState::Processing)
            {
                g.setFont (lookAndFeel.getSemiBoldFont (11.0f).withExtraKerningFactor (0.04f));
                g.setColour (PreVerbTheme::textPrimary);
                g.drawText ("RENDERING REVERSE SWELL...", inner, juce::Justification::centred, false);
            }
            else if (processor.hasRenderedSwell())
            {
                drawWaveSilhouette (g, inner, processor.getWaveformPeaks(), PreVerbTheme::accentSignal);
                g.setColour (PreVerbTheme::bgBase.withAlpha (0.45f));
                g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());
            }
            else
            {
                g.setFont (lookAndFeel.getMediumFont (11.0f).withExtraKerningFactor (0.04f));
                g.setColour (PreVerbTheme::textMuted);
                g.drawText ("SWITCH TO MIX AND DRAG ON WAVEFORM TO DRAW A PRE-VERB BLOCK", inner, juce::Justification::centred, false);
            }
        }
        else
        {
            // Draw base dry vocal waveform.
            const auto rawPeaks = processor.getRawWaveformPeaks();
            const juce::Colour dryCol = (viewMode == WaveformViewMode::Mix)
                                            ? PreVerbTheme::textMuted.withAlpha (0.72f)
                                            : PreVerbTheme::textPrimary;
            drawWaveSilhouette (g, inner, rawPeaks, dryCol);

            // In MIX mode, overlay the ACTUAL RENDERED REVERSE-REVERB SWELL PREVIEW in vivid orange!
            if (viewMode == WaveformViewMode::Mix && processor.hasRenderedSwell() && isTimeline)
            {
                drawWaveSilhouette (g, inner, processor.getWaveformPeaks(), PreVerbTheme::accentSignal.withAlpha (0.90f));
            }
            else if (viewMode == WaveformViewMode::Mix && processor.hasRenderedSwell() && ! isTimeline)
            {
                // Single-clip mode: show rendered swell clearly in orange on top.
                drawWaveSilhouette (g, inner, processor.getWaveformPeaks(), PreVerbTheme::accentSignal.withAlpha (0.85f));
            }

            g.setColour (PreVerbTheme::bgBase.withAlpha (0.45f));
            g.drawHorizontalLine (static_cast<int> (std::llround (midY)), inner.getX(), inner.getRight());

            // Draw all selected vocal blocks [S, E].
            for (int i = 0; i < static_cast<int> (blocks.size()); ++i)
            {
                const auto& b = blocks[static_cast<size_t> (i)];
                const float sx = normToX (b.startNorm, inner);
                const float ex = normToX (b.endNorm, inner);
                if (ex < inner.getX() || sx > inner.getRight())
                    continue;

                const float clampedL = juce::jmax (inner.getX(), sx);
                const float clampedR = juce::jmin (inner.getRight(), ex);
                const juce::Rectangle<float> blockRect (clampedL, inner.getY(), juce::jmax (1.0f, clampedR - clampedL), inner.getHeight());
                const bool isSel = (i == selIdx);

                // Subtle highlight fill over the selected vocal block.
                g.setColour (PreVerbTheme::textPrimary.withAlpha (isSel ? 0.14f : 0.08f));
                g.fillRect (blockRect);

                // Top bar marking active block span.
                g.setColour (isSel ? PreVerbTheme::textPrimary : PreVerbTheme::borderControl);
                g.fillRect (clampedL, inner.getY(), juce::jmax (1.0f, clampedR - clampedL), 2.5f);

                auto drawEdge = [&] (float x, const juce::String& tag, bool alignLeft)
                {
                    if (x < inner.getX() - 2.0f || x > inner.getRight() + 2.0f)
                        return;
                    g.setColour (PreVerbTheme::accentSignal);
                    g.fillRect (x - 1.0f, inner.getY(), 2.0f, inner.getHeight());

                    const float tabW = 14.0f;
                    const float tabH = 15.0f;
                    const float tabX = alignLeft ? x : (x - tabW);
                    const juce::Rectangle<float> tab (tabX, inner.getY(), tabW, tabH);
                    g.fillRoundedRectangle (tab, 2.0f);
                    g.setFont (lookAndFeel.getSemiBoldFont (9.5f));
                    g.setColour (PreVerbTheme::bgBase);
                    g.drawText (tag, tab, juce::Justification::centred, false);
                };

                drawEdge (sx, "S", true);
                drawEdge (ex, "E", false);
            }

            // Live block currently being drawn by user.
            if (dragMode == DragMode::DrawNewBlock)
            {
                const float n0 = juce::jmin (drawAnchorNorm, drawCurrentNorm);
                const float n1 = juce::jmax (drawAnchorNorm, drawCurrentNorm);
                const float x0 = normToX (n0, inner);
                const float x1 = normToX (n1, inner);
                const juce::Rectangle<float> draftRect (x0, inner.getY(), juce::jmax (2.0f, x1 - x0), inner.getHeight());
                g.setColour (PreVerbTheme::accentSignal.withAlpha (0.20f));
                g.fillRect (draftRect);
                g.setColour (PreVerbTheme::accentSignal);
                g.drawRect (draftRect, 1.5f);
            }

            // Helpful inline prompt when long track is loaded but no blocks drawn yet.
            if (isTimeline && blocks.empty() && dragMode != DragMode::DrawNewBlock)
            {
                const auto badge = inner.withSizeKeepingCentre (330.0f, 24.0f);
                g.setColour (PreVerbTheme::bgBase.withAlpha (0.85f));
                g.fillRoundedRectangle (badge, 3.0f);
                g.setColour (PreVerbTheme::borderControl);
                g.drawRoundedRectangle (badge, 3.0f, 1.0f);
                g.setFont (lookAndFeel.getSemiBoldFont (10.5f).withExtraKerningFactor (0.04f));
                g.setColour (PreVerbTheme::textPrimary);
                g.drawText ("CLICK AND DRAG ON WAVEFORM TO DRAW A PRE-VERB BLOCK", badge, juce::Justification::centred, false);
            }

            // Non-blocking processing banner while re-rendering in background.
            if (st == PluginState::Processing)
            {
                const auto badge = juce::Rectangle<float> (inner.getRight() - 148.0f, inner.getBottom() - 24.0f, 144.0f, 20.0f);
                g.setColour (PreVerbTheme::bgBase.withAlpha (0.90f));
                g.fillRoundedRectangle (badge, 3.0f);
                g.setColour (PreVerbTheme::accentSignal);
                g.drawRoundedRectangle (badge, 3.0f, 1.0f);
                g.setFont (lookAndFeel.getSemiBoldFont (10.0f));
                g.setColour (PreVerbTheme::textPrimary);
                g.drawText ("RENDERING SWELL...", badge, juce::Justification::centred, false);
            }

            if (st == PluginState::Error)
            {
                const auto msg = processor.getErrorMessage();
                if (msg.isNotEmpty())
                {
                    const auto badge = inner.withSizeKeepingCentre (juce::jmin (inner.getWidth() - 16.0f, 440.0f), 24.0f);
                    g.setColour (PreVerbTheme::bgBase.withAlpha (0.92f));
                    g.fillRoundedRectangle (badge, 3.0f);
                    g.setColour (PreVerbTheme::stateDanger);
                    g.drawRoundedRectangle (badge, 3.0f, 1.0f);
                    g.setFont (lookAndFeel.getSemiBoldFont (10.5f));
                    g.drawText (msg, badge, juce::Justification::centred, false);
                }
            }
        }

        // Real-time playhead cursor.
        const float progress = processor.getPreviewProgressNorm();
        const auto pMode = processor.getActivePreviewMode();
        if (progress >= 0.0f && pMode != PreviewMode::None)
        {
            const float px = normToX (progress, inner);
            if (px >= inner.getX() && px <= inner.getRight())
            {
                g.setColour (PreVerbTheme::textPrimary);
                g.fillRect (px - 0.75f, inner.getY(), 1.5f, inner.getHeight());
            }
        }
    }

    // File drop hover overlay.
    if (fileDragHover)
    {
        g.setColour (PreVerbTheme::bgBase.withAlpha (0.78f));
        g.fillRoundedRectangle (panel, 4.0f);
        g.setFont (lookAndFeel.getSemiBoldFont (13.0f).withExtraKerningFactor (0.06f));
        g.setColour (PreVerbTheme::accentSignal);
        g.drawText ("DROP AUDIO FILE TO LOAD TIMELINE", panel, juce::Justification::centred, false);
    }
}

// =============================================================================
MinimapView::MinimapView (PreVerbAudioProcessor& proc, WaveformView& mainWave)
    : processor (proc),
      mainWaveform (mainWave)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void MinimapView::scrubToX (float x)
{
    const auto inner = getLocalBounds().reduced (4, 3).toFloat();
    if (inner.getWidth() <= 0.0f)
        return;

    const float zoom = mainWaveform.getZoom();
    const float span = 1.0f / zoom;
    const float clickNorm = juce::jlimit (0.0f, 1.0f, (x - inner.getX()) / inner.getWidth());
    mainWaveform.setViewStart (clickNorm - span * 0.5f);
    repaint();
}

void MinimapView::mouseDown (const juce::MouseEvent& e)
{
    scrubToX (e.position.x);
}

void MinimapView::mouseDrag (const juce::MouseEvent& e)
{
    scrubToX (e.position.x);
}

void MinimapView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto inner = getLocalBounds().reduced (4, 3).toFloat();
    if (std::abs (wheel.deltaY) > 0.0f)
    {
        const float anchor = juce::jlimit (0.0f, 1.0f, (e.position.x - inner.getX()) / juce::jmax (1.0f, inner.getWidth()));
        mainWaveform.zoomBy ((wheel.deltaY > 0.0f) ? 1.25f : 0.8f, anchor);
        repaint();
    }
}

void MinimapView::paint (juce::Graphics& g)
{
    const auto panel = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (PreVerbTheme::bgPanel);
    g.fillRoundedRectangle (panel, 3.0f);
    g.setColour (PreVerbTheme::borderSubtle);
    g.drawRoundedRectangle (panel, 3.0f, 1.0f);

    const auto inner = getLocalBounds().reduced (4, 3).toFloat();
    const float midY = inner.getCentreY();
    const float halfH = inner.getHeight() * 0.42f;

    if (processor.hasCachedDrySlice())
    {
        const auto peaks = processor.getRawWaveformPeaks();
        const int cols = juce::jmax (1, static_cast<int> (inner.getWidth()));
        const int n = static_cast<int> (peaks.size());

        g.setColour (PreVerbTheme::textMuted.withAlpha (0.55f));
        for (int c = 0; c < cols; ++c)
        {
            const int i0 = (c * n) / cols;
            const int i1 = juce::jmax (i0, ((c + 1) * n) / cols - 1);
            float m = 0.0f;
            for (int i = i0; i <= i1 && i < n; ++i)
                m = juce::jmax (m, peaks[static_cast<size_t> (i)]);
            const float x = inner.getX() + static_cast<float> (c);
            const float h = juce::jmax (1.0f, m * halfH);
            g.drawVerticalLine (static_cast<int> (x), midY - h, midY + h);
        }

        // Draw orange markers for every block on the minimap.
        const auto blocks = processor.getBlocks();
        g.setColour (PreVerbTheme::accentSignal.withAlpha (0.45f));
        for (const auto& b : blocks)
        {
            const float bx = inner.getX() + b.startNorm * inner.getWidth();
            const float bw = juce::jmax (2.0f, (b.endNorm - b.startNorm) * inner.getWidth());
            g.fillRect (bx, inner.getY(), bw, inner.getHeight());
        }
    }

    // Draw visible viewport rectangle.
    const float zoom = mainWaveform.getZoom();
    const float span = 1.0f / zoom;
    const float vx = inner.getX() + mainWaveform.getViewStart() * inner.getWidth();
    const float vw = juce::jmax (12.0f, span * inner.getWidth());
    const juce::Rectangle<float> viewRect (vx, inner.getY(), juce::jmin (vw, inner.getRight() - vx), inner.getHeight());

    g.setColour (PreVerbTheme::textPrimary.withAlpha (0.10f));
    g.fillRoundedRectangle (viewRect, 2.0f);
    g.setColour (PreVerbTheme::borderControl);
    g.drawRoundedRectangle (viewRect, 2.0f, 1.0f);
}

// =============================================================================
PreVerbAudioProcessorEditor::PreVerbAudioProcessorEditor (PreVerbAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      waveformView (p, lookAndFeel),
      minimapView (p, waveformView),
      dragWavButton (p)
{
    setLookAndFeel (&lookAndFeel);
    setResizable (false, false);
    setWantsKeyboardFocus (true);

    waveformView.onViewportChanged = [this]
    {
        updateControlStates();
        repaint (toolbarBounds);
        minimapView.repaint();
    };
    waveformView.onBlocksChanged = [this]
    {
        updateControlStates();
        repaint (topBarBounds);
        repaint (toolbarBounds);
        minimapView.repaint();
    };
    waveformView.onFileLoaded = [this]
    {
        updateControlStates();
        repaint (topBarBounds);
        repaint (toolbarBounds);
        minimapView.repaint();
    };

    // Waveform toolbar controls (flat 28px height)
    auto setupToggleBtn = [this] (juce::TextButton& b, const juce::String& tip, juce::Colour onCol)
    {
        b.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
        b.setColour (juce::TextButton::buttonOnColourId, onCol);
        b.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
        b.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
        b.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        b.setTooltip (tip);
        addAndMakeVisible (b);
    };

    setupToggleBtn (viewMixButton,
                    "EN: Timeline view: draw blocks on dry audio and preview orange swells inline.\nID: Tampilan timeline: blok langsung di audio asli dan lihat preview efek oranye.",
                    PreVerbTheme::stateReady);
    viewMixButton.onClick = [this]
    {
        waveformView.setViewMode (WaveformViewMode::Mix);
        updateControlStates();
        repaint (toolbarBounds);
    };

    setupToggleBtn (viewSwellButton,
                    "EN: Show rendered reverse reverb swell stem only.\nID: Tampilkan bentuk gelombang hasil efek reverse reverb saja.",
                    PreVerbTheme::stateReady);
    viewSwellButton.onClick = [this]
    {
        waveformView.setViewMode (WaveformViewMode::Swell);
        updateControlStates();
        repaint (toolbarBounds);
    };

    setupToggleBtn (viewRawButton,
                    "EN: Show raw dry audio with editable S/E blocks.\nID: Tampilkan audio mentah dengan blok S/E yang bisa diedit.",
                    PreVerbTheme::stateReady);
    viewRawButton.onClick = [this]
    {
        waveformView.setViewMode (WaveformViewMode::Raw);
        updateControlStates();
        repaint (toolbarBounds);
    };

    setupToggleBtn (undoButton,
                    "EN: Undo last block edit (Ctrl+Z).\nID: Batalkan perubahan blok terakhir (Ctrl+Z).",
                    PreVerbTheme::bgPanel);
    undoButton.onClick = [this]
    {
        processor.undoBlocks();
        updateControlStates();
        waveformView.repaint();
        minimapView.repaint();
        repaint (toolbarBounds);
    };

    setupToggleBtn (redoButton,
                    "EN: Redo block edit (Ctrl+Y).\nID: Ulangi perubahan blok (Ctrl+Y).",
                    PreVerbTheme::bgPanel);
    redoButton.onClick = [this]
    {
        processor.redoBlocks();
        updateControlStates();
        waveformView.repaint();
        minimapView.repaint();
        repaint (toolbarBounds);
    };

    setupToggleBtn (clearButton,
                    "EN: Clear all drawn pre-verb blocks.\nID: Hapus semua blok pre-verb yang sudah digambar.",
                    PreVerbTheme::bgPanel);
    clearButton.onClick = [this]
    {
        processor.clearBlocks();
        updateControlStates();
        waveformView.repaint();
        minimapView.repaint();
        repaint (topBarBounds);
        repaint (toolbarBounds);
    };

    setupToggleBtn (loopButton,
                    "EN: Loop preview playback continuously.\nID: Ulang terus pemutaran preview (loop).",
                    PreVerbTheme::accentSignal);
    loopButton.onClick = [this]
    {
        processor.setLoopEnabled (! processor.isLoopEnabled());
        updateControlStates();
    };

    zoomOutButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    zoomOutButton.setTooltip ("EN: Zoom out waveform view.\nID: Perkecil tampilan waveform.");
    zoomOutButton.onClick = [this] { waveformView.zoomBy (0.75f, 0.5f); };
    addAndMakeVisible (zoomOutButton);

    zoomInButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    zoomInButton.setTooltip ("EN: Zoom in waveform view (1.0x-32.0x, or scroll mouse wheel).\nID: Perbesar tampilan waveform (1.0x-32.0x, atau scroll mouse).");
    zoomInButton.onClick = [this] { waveformView.zoomBy (1.35f, 0.5f); };
    addAndMakeVisible (zoomInButton);

    zoomResetButton.setTooltip ("EN: Reset waveform zoom and pan to 1.0x.\nID: Kembalikan zoom dan posisi waveform ke 1.0x.");
    zoomResetButton.onClick = [this] { waveformView.resetZoom(); };
    addAndMakeVisible (zoomResetButton);

    waveformView.setTooltip ("EN: Drop WAV/MP3/FLAC here. Left-drag to draw a block, drag S/E edges to resize, right-click block to delete, scroll to zoom.\nID: Seret file WAV/MP3/FLAC ke sini. Klik-geser untuk nge-blok, geser S/E untuk ubah ukuran, klik kanan blok untuk hapus, scroll untuk zoom.");
    addAndMakeVisible (waveformView);

    minimapView.setTooltip ("EN: Minimap navigator: click or drag to pan zoomed timeline, scroll to zoom.\nID: Peta navigasi: klik atau geser untuk pindah posisi timeline, scroll untuk zoom.");
    addAndMakeVisible (minimapView);

    // Control strip action buttons (all 44px tall, explicit tab order 1..6)
    recButton.setClickingTogglesState (false);
    recButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    recButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    recButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    recButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    recButton.setWantsKeyboardFocus (true);
    recButton.setExplicitFocusOrder (1);
    recButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    recButton.setTooltip ("EN: Record long vocal audio (up to 120s) to draw multiple pre-verb blocks.\nID: Rekam vokal panjang (hingga 120 detik) untuk nge-blok banyak efek sekaligus.");
    recButton.onClick = [this]
    {
        processor.toggleLongRecord();
        if (! processor.isLongRecording() && processor.hasCachedDrySlice())
        {
            waveformView.setViewMode (WaveformViewMode::Mix);
            waveformView.resetZoom();
        }
        updateControlStates();
        repaint();
        waveformView.repaint();
        minimapView.repaint();
    };
    addAndMakeVisible (recButton);

    armButton.setClickingTogglesState (false);
    armButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    armButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    armButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    armButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    armButton.setWantsKeyboardFocus (true);
    armButton.setExplicitFocusOrder (2);
    armButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    armButton.setTooltip ("EN: Arm short auto-capture when input crosses THRESH.\nID: Siagakan rekam otomatis pendek saat sinyal melewati THRESH.");
    armButton.onClick = [this]
    {
        processor.toggleArm();
        updateControlStates();
        repaint();
        waveformView.repaint();
    };
    addAndMakeVisible (armButton);

    nowButton.setClickingTogglesState (false);
    nowButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    nowButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    nowButton.setWantsKeyboardFocus (true);
    nowButton.setExplicitFocusOrder (3);
    nowButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    nowButton.setTooltip ("EN: Capture short slice immediately without waiting for threshold.\nID: Rekam potongan pendek langsung sekarang tanpa menunggu threshold.");
    nowButton.onClick = [this]
    {
        processor.triggerManualCaptureNow();
        updateControlStates();
        repaint();
        waveformView.repaint();
    };
    addAndMakeVisible (nowButton);

    playButton.setClickingTogglesState (false);
    playButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    playButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    playButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    playButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    playButton.setWantsKeyboardFocus (true);
    playButton.setExplicitFocusOrder (4);
    playButton.setTooltip ("EN: Preview rendered swell (plays Dry+Swell mix in MIX view, or Swell solo in SWELL view).\nID: Dengarkan hasil efek (putar Dry+Efek di mode MIX, atau efek saja di mode SWELL).");
    playButton.onClick = [this]
    {
        float s = 0.0f, e = 1.0f;
        computePreviewRange (s, e);
        const auto mode = (waveformView.getViewMode() == WaveformViewMode::Mix && processor.isTimelineMode())
                              ? PreviewMode::Mix
                              : PreviewMode::Swell;
        processor.triggerPreview (mode, s, e);
        updateControlStates();
    };
    addAndMakeVisible (playButton);

    rawPlayButton.setClickingTogglesState (false);
    rawPlayButton.setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    rawPlayButton.setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::stateReady);
    rawPlayButton.setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    rawPlayButton.setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    rawPlayButton.setWantsKeyboardFocus (true);
    rawPlayButton.setExplicitFocusOrder (5);
    rawPlayButton.setTooltip ("EN: Audition raw dry audio without effects.\nID: Dengarkan rekaman mentah tanpa efek.");
    rawPlayButton.onClick = [this]
    {
        float s = 0.0f, e = 1.0f;
        computePreviewRange (s, e);
        processor.triggerPreview (PreviewMode::Raw, s, e);
        updateControlStates();
    };
    addAndMakeVisible (rawPlayButton);

    dragWavButton.setClickingTogglesState (false);
    dragWavButton.setWantsKeyboardFocus (true);
    dragWavButton.setExplicitFocusOrder (6);
    dragWavButton.setTooltip ("EN: Drag rendered 32-bit float WAV (aligned 1:1 with timeline) onto FL Studio Playlist.\nID: Seret file WAV 32-bit float hasil render (sejajar 1:1 dengan timeline) ke Playlist FL Studio.");
    addAndMakeVisible (dragWavButton);

    // 8 rotary knobs (focus order 7..14)
    auto& apvts = processor.getAPVTS();

    sliceKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "SLICE", apvts, PreVerbAudioProcessor::kParamSliceMs,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " ms"; }, 7,
        "EN: Capture duration for ARM/NOW (150-800 ms).\nID: Durasi rekaman untuk ARM/NOW (150-800 ms).");

    threshKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "THRESH", apvts, PreVerbAudioProcessor::kParamThreshDb,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " dB"; }, 8,
        "EN: Auto-capture trigger threshold (-60 to -6 dB).\nID: Batas level pemicu rekam otomatis (-60 sampai -6 dB).");

    lengthKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "LENGTH", apvts, PreVerbAudioProcessor::kParamLength,
        [] (double v) { return formatLengthChoice (v); }, 9,
        "EN: Swell duration synced to host BPM.\nID: Panjang efek swell sesuai BPM FL Studio.");

    sizeKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "SIZE", apvts, PreVerbAudioProcessor::kParamSize,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + "%"; }, 10,
        "EN: Reverb room size and tail sustain (0-100%).\nID: Ukuran ruang reverb dan panjang ekor gema (0-100%).");

    hpfKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "HPF", apvts, PreVerbAudioProcessor::kParamHpfHz,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v))) + " Hz"; }, 11,
        "EN: High-pass filter to cut low-end mud (20-1000 Hz).\nID: Filter low-cut untuk membersihkan suara bass yang keruh (20-1000 Hz).");

    lpfKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "LPF", apvts, PreVerbAudioProcessor::kParamLpfHz,
        [] (double v)
        {
            if (v >= 1000.0)
                return juce::String (v / 1000.0, 1) + " kHz";
            return juce::String (static_cast<int> (std::llround (v))) + " Hz";
        }, 12,
        "EN: Low-pass filter to tame harsh highs (1-20 kHz).\nID: Filter high-cut untuk meredam frekuensi tinggi yang tajam (1-20 kHz).");

    curveKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "CURVE", apvts, PreVerbAudioProcessor::kParamCurve,
        [] (double v) { return juce::String (static_cast<int> (std::llround (v * 100.0))) + "%"; }, 13,
        "EN: Swell start shape: 0% rises early (full bar), 100% rushes late.\nID: Bentuk mulai efek: 0% naik lebih awal (penuh 1 bar), 100% naik di akhir.");

    outKnob = std::make_unique<PreVerbKnobControl> (
        lookAndFeel, "OUT", apvts, PreVerbAudioProcessor::kParamOutputDb,
        [] (double v) { return juce::String (v, 1) + " dB"; }, 14,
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

bool PreVerbAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress ('z', juce::ModifierKeys::ctrlModifier, 0))
    {
        processor.undoBlocks();
        updateControlStates();
        waveformView.repaint();
        minimapView.repaint();
        return true;
    }
    if (key == juce::KeyPress ('y', juce::ModifierKeys::ctrlModifier, 0))
    {
        processor.redoBlocks();
        updateControlStates();
        waveformView.repaint();
        minimapView.repaint();
        return true;
    }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        const int sel = processor.getSelectedBlockIndex();
        if (sel >= 0)
        {
            processor.removeBlock (sel);
            updateControlStates();
            waveformView.repaint();
            minimapView.repaint();
            return true;
        }
    }
    return false;
}

void PreVerbAudioProcessorEditor::computePreviewRange (float& outStartNorm, float& outEndNorm) const
{
    outStartNorm = 0.0f;
    outEndNorm = 1.0f;

    if (! processor.isTimelineMode())
    {
        if (waveformView.getViewMode() == WaveformViewMode::Raw)
        {
            outStartNorm = processor.getTrimStartNorm();
            outEndNorm = processor.getTrimEndNorm();
        }
        return;
    }

    // If zoomed in, play the visible viewport range; if a block is selected at 1.0x, play from lead-in before block to block end.
    if (waveformView.getZoom() > 1.01f)
    {
        outStartNorm = waveformView.getViewStart();
        outEndNorm = juce::jmin (1.0f, outStartNorm + 1.0f / waveformView.getZoom());
        return;
    }

    const int sel = processor.getSelectedBlockIndex();
    const auto blocks = processor.getBlocks();
    if (sel >= 0 && sel < static_cast<int> (blocks.size()))
    {
        const double totalMs = processor.getCachedDryDurationMs();
        const double beats = SwellRenderer::beatsForLengthIndex (processor.getActiveLengthIndex());
        const double bpm = juce::jmax (1.0, processor.getHostBpm());
        const double swellMs = (60.0 / bpm) * beats * 1000.0;
        const float leadNorm = (totalMs > 1.0) ? static_cast<float> (swellMs / totalMs) : 0.25f;
        outStartNorm = juce::jmax (0.0f, blocks[static_cast<size_t> (sel)].startNorm - leadNorm);
        outEndNorm = juce::jmin (1.0f, blocks[static_cast<size_t> (sel)].endNorm + 0.02f);
    }
}

void PreVerbAudioProcessorEditor::resized()
{
    // Exact 820x440 layout: 16 + 36 + 10 + 28 + 6 + 180 + 6 + 34 + 12 + 96 + 16 = 440 px
    auto bounds = getLocalBounds().reduced (16);
    topBarBounds = bounds.removeFromTop (36);
    bounds.removeFromTop (10);
    toolbarBounds = bounds.removeFromTop (28);
    bounds.removeFromTop (6);
    waveformBounds = bounds.removeFromTop (180);
    bounds.removeFromTop (6);
    minimapBounds = bounds.removeFromTop (34);
    bounds.removeFromTop (12);
    controlStripBounds = bounds.removeFromTop (96);

    // Waveform Toolbar (788x28)
    auto tb = toolbarBounds;
    viewMixButton.setBounds (tb.removeFromLeft (46));
    tb.removeFromLeft (4);
    viewSwellButton.setBounds (tb.removeFromLeft (56));
    tb.removeFromLeft (4);
    viewRawButton.setBounds (tb.removeFromLeft (46));
    tb.removeFromLeft (8);
    undoButton.setBounds (tb.removeFromLeft (48));
    tb.removeFromLeft (4);
    redoButton.setBounds (tb.removeFromLeft (48));
    tb.removeFromLeft (4);
    clearButton.setBounds (tb.removeFromLeft (52));
    tb.removeFromLeft (8);
    loopButton.setBounds (tb.removeFromLeft (48));
    tb.removeFromLeft (10);

    zoomResetButton.setBounds (tb.removeFromRight (48));
    tb.removeFromRight (4);
    zoomInButton.setBounds (tb.removeFromRight (26));
    zoomReadoutBounds = tb.removeFromRight (40);
    zoomOutButton.setBounds (tb.removeFromRight (26));
    tb.removeFromRight (8);

    durationReadoutBounds = tb;

    waveformView.setBounds (waveformBounds);
    minimapView.setBounds (minimapBounds);

    // Control Strip: left action group 260px + 12px gap + right knob group 516px = 788px
    auto strip = controlStripBounds;
    auto actionArea = strip.removeFromLeft (260);
    strip.removeFromLeft (12);
    auto knobArea = strip;

    auto topRow = actionArea.removeFromTop (44);
    recButton.setBounds (topRow.removeFromLeft (84));
    topRow.removeFromLeft (6);
    armButton.setBounds (topRow.removeFromLeft (100));
    topRow.removeFromLeft (6);
    nowButton.setBounds (topRow.removeFromLeft (64));

    actionArea.removeFromTop (8);
    auto bottomRow = actionArea.removeFromTop (44);
    playButton.setBounds (bottomRow.removeFromLeft (84));
    bottomRow.removeFromLeft (6);
    rawPlayButton.setBounds (bottomRow.removeFromLeft (74));
    bottomRow.removeFromLeft (6);
    dragWavButton.setBounds (bottomRow.removeFromLeft (90));

    knobArea.removeFromLeft (2); // Center 8 * 64 = 512px inside 516px
    constexpr int knobSlotWidth = 64;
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
    const int bGen = processor.getBlocksGeneration();
    const int bpmRounded = static_cast<int> (std::llround (processor.getHostBpm()));
    const bool isFallback = processor.isUsingFallbackBpm();
    const int lengthIdx = processor.getActiveLengthIndex();
    const bool hotWarn = processor.hasHotInputWarning();
    const auto pMode = processor.getActivePreviewMode();

    const bool stateChanged = (st != lastState);
    const bool liveMeterActive = (st == PluginState::Armed || st == PluginState::Recording);
    const bool topBarDirty = stateChanged || (bpmRounded != lastBpmRounded) || (isFallback != lastFallbackBpm) || (bGen != lastBlocksGen);
    const bool toolbarDirty = stateChanged || (lengthIdx != lastLengthIdx) || (hotWarn != lastHotWarning)
                              || (rawGen != lastRawGen) || (bGen != lastBlocksGen);
    const bool waveDirty = liveMeterActive
                           || (pMode != PreviewMode::None)
                           || (pMode != lastPreviewMode)
                           || stateChanged
                           || (renderGen != lastRenderGen)
                           || (rawGen != lastRawGen)
                           || (bGen != lastBlocksGen)
                           || (lengthIdx != lastLengthIdx);

    if (topBarDirty || toolbarDirty || waveDirty || (pMode != lastPreviewMode))
        updateControlStates();

    if (topBarDirty)
        repaint (topBarBounds);
    if (toolbarDirty)
        repaint (toolbarBounds);
    if (waveDirty)
        waveformView.repaint();
    if (rawGen != lastRawGen || bGen != lastBlocksGen)
        minimapView.repaint();

    lastState = st;
    lastRenderGen = renderGen;
    lastRawGen = rawGen;
    lastBlocksGen = bGen;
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
    const bool isRecording = (st == PluginState::Recording);
    const bool isArmed = (st == PluginState::Armed);
    const bool isReady = (st == PluginState::Ready) && processor.hasRenderedSwell();
    const bool hasRaw = processor.hasCachedDrySlice();
    const auto mode = processor.getActivePreviewMode();

    // Waveform toolbar toggles
    const auto vMode = waveformView.getViewMode();
    viewMixButton.setToggleState (vMode == WaveformViewMode::Mix, juce::dontSendNotification);
    viewSwellButton.setToggleState (vMode == WaveformViewMode::Swell, juce::dontSendNotification);
    viewRawButton.setEnabled (hasRaw);
    viewRawButton.setToggleState (vMode == WaveformViewMode::Raw && hasRaw, juce::dontSendNotification);
    viewRawButton.setMouseCursor (hasRaw ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    const bool canU = processor.canUndo();
    const bool canR = processor.canRedo();
    const bool hasBlocks = processor.getBlockCount() > 0;
    undoButton.setEnabled (canU);
    redoButton.setEnabled (canR);
    clearButton.setEnabled (hasBlocks);
    undoButton.setMouseCursor (canU ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    redoButton.setMouseCursor (canR ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    clearButton.setMouseCursor (hasBlocks ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    loopButton.setToggleState (processor.isLoopEnabled(), juce::dontSendNotification);

    const bool isZoomed = (waveformView.getZoom() > 1.01f);
    zoomResetButton.setEnabled (isZoomed);
    zoomResetButton.setMouseCursor (isZoomed ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    // Control strip buttons
    recButton.setEnabled (! isProcessing);
    recButton.setToggleState (isRecording, juce::dontSendNotification);
    recButton.setButtonText (isRecording ? "STOP REC" : "REC");
    recButton.setMouseCursor (recButton.isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    armButton.setEnabled (! isProcessing && ! isRecording);
    armButton.setToggleState (isArmed, juce::dontSendNotification);
    armButton.setButtonText (isArmed ? "ARMED" : "ARM");
    armButton.setMouseCursor (armButton.isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    nowButton.setEnabled (! isProcessing && ! isRecording);
    nowButton.setMouseCursor (nowButton.isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    const bool playingMain = (mode == PreviewMode::Swell || mode == PreviewMode::Mix);
    playButton.setEnabled (isReady);
    playButton.setToggleState (playingMain, juce::dontSendNotification);
    playButton.setButtonText (playingMain ? "STOP" : "PLAY");
    playButton.setMouseCursor (isReady ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    const bool playingRaw = (mode == PreviewMode::Raw);
    rawPlayButton.setEnabled (hasRaw && ! isRecording);
    rawPlayButton.setToggleState (playingRaw, juce::dontSendNotification);
    rawPlayButton.setButtonText (playingRaw ? "STOP" : "RAW");
    rawPlayButton.setMouseCursor (rawPlayButton.isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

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
    g.drawText ("PREVERB", area.withWidth (140), juce::Justification::centredLeft, false);

    // Subtle version tag beside wordmark
    g.setFont (lookAndFeel.getMediumFont (10.0f));
    g.setColour (PreVerbTheme::textMuted);
    g.drawText ("v2.0", area.withTrimmedLeft (100).withWidth (40), juce::Justification::centredLeft, false);

    const auto st = processor.getPluginState();
    juce::Colour dotCol = PreVerbTheme::textMuted;
    juce::String statusText = "IDLE";

    switch (st)
    {
        case PluginState::Idle:       dotCol = PreVerbTheme::textMuted;    statusText = "IDLE"; break;
        case PluginState::Armed:      dotCol = PreVerbTheme::accentSignal; statusText = "ARMED"; break;
        case PluginState::Recording:  dotCol = PreVerbTheme::accentSignal; statusText = "RECORDING"; break;
        case PluginState::Processing: dotCol = PreVerbTheme::accentSignal; statusText = "PROCESSING"; break;
        case PluginState::Ready:      dotCol = PreVerbTheme::stateReady;   statusText = "READY"; break;
        case PluginState::Error:      dotCol = PreVerbTheme::stateDanger;  statusText = "ERROR"; break;
    }

    auto rightArea = area;
    auto statusBox = rightArea.removeFromRight (114);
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
    g.setFont (lookAndFeel.getMediumFont (10.0f));
    g.setColour (PreVerbTheme::textMuted);

    juce::String infoText;
    if (processor.hasCachedDrySlice())
    {
        const int bc = processor.getBlockCount();
        const double durSec = processor.getCachedDryDurationMs() / 1000.0;
        if (processor.isTimelineMode())
            infoText = juce::String (bc) + (bc == 1 ? " BLOCK · " : " BLOCKS · ") + juce::String (durSec, 1) + " s";
        else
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

    g.setFont (lookAndFeel.getSemiBoldFont (11.0f));
    g.setColour (PreVerbTheme::textPrimary);
    g.drawText (juce::String (waveformView.getZoom(), 1) + "x",
                zoomReadoutBounds,
                juce::Justification::centred,
                false);
}
