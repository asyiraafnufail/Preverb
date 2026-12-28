#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

PreVerbAudioProcessor::PreVerbAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    apvts.addParameterListener (kParamSliceMs, this);
    apvts.addParameterListener (kParamThreshDb, this);
    apvts.addParameterListener (kParamLength, this);
    apvts.addParameterListener (kParamSize, this);
    apvts.addParameterListener (kParamHpfHz, this);
    apvts.addParameterListener (kParamLpfHz, this);
    apvts.addParameterListener (kParamCurve, this);
    apvts.addParameterListener (kParamOutputDb, this);

    sliceMsAtomic.store (apvts.getRawParameterValue (kParamSliceMs)->load(), std::memory_order_release);
    const float thDb = apvts.getRawParameterValue (kParamThreshDb)->load();
    threshDbAtomic.store (thDb, std::memory_order_release);
    triggerThresholdLinear.store (juce::Decibels::decibelsToGain (thDb), std::memory_order_release);
    outputGainAtomic.store (juce::Decibels::decibelsToGain (apvts.getRawParameterValue (kParamOutputDb)->load()), std::memory_order_release);

    startTimerHz (30);
}

PreVerbAudioProcessor::~PreVerbAudioProcessor()
{
    stopTimer();
    apvts.removeParameterListener (kParamSliceMs, this);
    apvts.removeParameterListener (kParamThreshDb, this);
    apvts.removeParameterListener (kParamLength, this);
    apvts.removeParameterListener (kParamSize, this);
    apvts.removeParameterListener (kParamHpfHz, this);
    apvts.removeParameterListener (kParamLpfHz, this);
    apvts.removeParameterListener (kParamCurve, this);
    apvts.removeParameterListener (kParamOutputDb, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout PreVerbAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamSliceMs, 1),
        "Slice",
        juce::NormalisableRange<float> (150.0f, 800.0f, 1.0f),
        350.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamThreshDb, 1),
        "Threshold",
        juce::NormalisableRange<float> (-60.0f, -6.0f, 0.5f),
        -36.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID (kParamLength, 1),
        "Length",
        juce::StringArray { "1/2 Beat", "1 Beat", "2 Beats", "1 Bar", "2 Bars" },
        3));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamSize, 1),
        "Size",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        85.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    juce::NormalisableRange<float> hpfRange (20.0f, 1000.0f, 1.0f);
    hpfRange.setSkewForCentre (180.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamHpfHz, 1),
        "HPF",
        hpfRange,
        180.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    juce::NormalisableRange<float> lpfRange (1000.0f, 20000.0f, 1.0f);
    lpfRange.setSkewForCentre (6000.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamLpfHz, 1),
        "LPF",
        lpfRange,
        12000.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamCurve, 1),
        "Curve",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        0.30f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID (kParamOutputDb, 1),
        "Output",
        juce::NormalisableRange<float> (-24.0f, 0.0f, 0.1f),
        -3.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

void PreVerbAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = (sampleRate > 1000.0) ? sampleRate : 44100.0;

    preRollCapacity = juce::jmax (128, static_cast<int> (std::ceil (currentSampleRate * (kPreRollCapacityMs / 1000.0))));
    preRollBuffer.setSize (2, preRollCapacity, false, true, false);
    preRollBuffer.clear();
    preRollWritePos = 0;

    const int maxCaptureSamples = juce::jmax (1024, static_cast<int> (std::ceil (currentSampleRate * 1.0)));
    stagingCaptureBuffer.setSize (2, maxCaptureSamples, false, true, false);
    stagingCaptureBuffer.clear();

    isCapturing = false;
    captureClipped = false;
    captureWritePos = 0;
    captureTargetSamples = 0;
}

void PreVerbAudioProcessor::releaseResources()
{
    // Intentionally keep cachedDrySlice and rendered swell intact for FL Studio Smart Disable.
}

bool PreVerbAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    const auto inSet = layouts.getMainInputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;
    return inSet == outSet;
}

void PreVerbAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInChannels = getTotalNumInputChannels();
    const int numOutChannels = getTotalNumOutputChannels();

    for (int ch = numInChannels; ch < numOutChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || numInChannels <= 0)
        return;

    // Read host BPM (lock-free); fallback to 120 BPM when unavailable.
    bool gotHostBpm = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt > 1.0 && std::isfinite (*bpmOpt))
                {
                    hostBpm.store (*bpmOpt, std::memory_order_release);
                    usingFallbackBpm.store (false, std::memory_order_release);
                    gotHostBpm = true;
                }
            }
        }
    }
    if (! gotHostBpm)
    {
        hostBpm.store (120.0, std::memory_order_release);
        usingFallbackBpm.store (true, std::memory_order_release);
    }

    const bool armedNow = armRequested.load (std::memory_order_acquire)
                          && (renderer.getState() == PluginState::Armed)
                          && ! captureHandOffReady.load (std::memory_order_acquire);

    const float threshLin = triggerThresholdLinear.load (std::memory_order_acquire);
    const float* inL = buffer.getReadPointer (0);
    const float* inR = (numInChannels > 1) ? buffer.getReadPointer (1) : inL;

    const int preRollPrependSamples = juce::jlimit (1,
                                                    preRollCapacity - 1,
                                                    static_cast<int> (std::llround (currentSampleRate * (kPreRollPrependMs / 1000.0))));

    float blockPeak = 0.0f;
    bool forceManualNow = armedNow && manualCaptureRequested.exchange (false, std::memory_order_acq_rel);

    for (int i = 0; i < numSamples; ++i)
    {
        const float sL = inL[i];
        const float sR = inR[i];
        const float absPeak = juce::jmax (std::abs (sL), std::abs (sR));
        if (absPeak > blockPeak)
            blockPeak = absPeak;

        if (armedNow)
        {
            if (! isCapturing)
            {
                if (forceManualNow || absPeak >= threshLin)
                {
                    forceManualNow = false;
                    const int sliceMs = static_cast<int> (std::llround (sliceMsAtomic.load (std::memory_order_acquire)));
                    const int sliceSamples = static_cast<int> (std::llround (currentSampleRate * (juce::jlimit (150, 800, sliceMs) / 1000.0)));
                    captureTargetSamples = juce::jmin (stagingCaptureBuffer.getNumSamples(),
                                                       preRollPrependSamples + sliceSamples);
                    captureWritePos = 0;
                    captureClipped = (absPeak >= kHotInputThresholdLinear);

                    int readIdx = preRollWritePos - preRollPrependSamples;
                    if (readIdx < 0)
                        readIdx += preRollCapacity;

                    for (int p = 0; p < preRollPrependSamples && captureWritePos < captureTargetSamples; ++p)
                    {
                        stagingCaptureBuffer.setSample (0, captureWritePos, preRollBuffer.getSample (0, readIdx));
                        stagingCaptureBuffer.setSample (1, captureWritePos, preRollBuffer.getSample (1, readIdx));
                        ++captureWritePos;
                        if (++readIdx >= preRollCapacity)
                            readIdx = 0;
                    }

                    if (captureWritePos < captureTargetSamples)
                    {
                        stagingCaptureBuffer.setSample (0, captureWritePos, sL);
                        stagingCaptureBuffer.setSample (1, captureWritePos, sR);
                        ++captureWritePos;
                    }

                    isCapturing = true;
                }
            }
            else
            {
                if (absPeak >= kHotInputThresholdLinear)
                    captureClipped = true;

                if (captureWritePos < captureTargetSamples)
                {
                    stagingCaptureBuffer.setSample (0, captureWritePos, sL);
                    stagingCaptureBuffer.setSample (1, captureWritePos, sR);
                    ++captureWritePos;
                }

                if (captureWritePos >= captureTargetSamples)
                {
                    isCapturing = false;
                    armRequested.store (false, std::memory_order_release);
                    captureHandOffClipped.store (captureClipped, std::memory_order_release);
                    captureHandOffSamples.store (captureWritePos, std::memory_order_release);
                    captureHandOffReady.store (true, std::memory_order_release);
                }
            }
        }
        else if (isCapturing)
        {
            isCapturing = false;
            captureWritePos = 0;
        }

        preRollBuffer.setSample (0, preRollWritePos, sL);
        preRollBuffer.setSample (1, preRollWritePos, sR);
        if (++preRollWritePos >= preRollCapacity)
            preRollWritePos = 0;
    }

    const float prevPeak = liveInputPeak.load (std::memory_order_relaxed);
    const float smoothed = (blockPeak >= prevPeak) ? blockPeak : (prevPeak * 0.85f);
    liveInputPeak.store (smoothed, std::memory_order_release);

    // Audition playback (Swell or Raw dry slice), lock-free without breaking pass-through.
    if (previewStopRequested.exchange (false, std::memory_order_acq_rel))
    {
        activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
        previewProgressNorm.store (-1.0f, std::memory_order_release);
    }

    const int reqMode = requestedPreviewMode.exchange (static_cast<int> (PreviewMode::None), std::memory_order_acq_rel);
    if (reqMode != static_cast<int> (PreviewMode::None))
    {
        if (reqMode == static_cast<int> (PreviewMode::Swell))
        {
            if (const auto* renderBuf = renderer.getActiveRenderBufferForAudio())
            {
                previewStartSample = 0;
                previewEndSample = renderBuf->getNumSamples();
                previewReadPos = 0;
                previewLastGen = renderer.getActiveRenderGeneration();
                previewProgressNorm.store (0.0f, std::memory_order_release);
                activePreviewMode.store (reqMode, std::memory_order_release);
            }
        }
        else if (reqMode == static_cast<int> (PreviewMode::Raw))
        {
            if (const auto* rawBuf = renderer.getActiveRawBufferForAudio())
            {
                const int total = rawBuf->getNumSamples();
                if (total > 0)
                {
                    const float tStart = trimStartNorm.load (std::memory_order_acquire);
                    const float tEnd = trimEndNorm.load (std::memory_order_acquire);
                    previewStartSample = juce::jlimit (0, total - 1,
                                                       static_cast<int> (std::llround (tStart * static_cast<float> (total))));
                    previewEndSample = juce::jlimit (previewStartSample + 1, total,
                                                     static_cast<int> (std::llround (tEnd * static_cast<float> (total))));
                    previewReadPos = previewStartSample;
                    previewLastGen = renderer.getActiveRawGeneration();
                    previewProgressNorm.store (static_cast<float> (previewReadPos) / static_cast<float> (total), std::memory_order_release);
                    activePreviewMode.store (reqMode, std::memory_order_release);
                }
            }
        }
    }

    const auto mode = static_cast<PreviewMode> (activePreviewMode.load (std::memory_order_acquire));
    if (mode == PreviewMode::Swell)
    {
        const auto* renderBuf = renderer.getActiveRenderBufferForAudio();
        const int curGen = renderer.getActiveRenderGeneration();
        if (renderBuf == nullptr || curGen != previewLastGen || renderBuf->getNumSamples() <= 0)
        {
            activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
            previewProgressNorm.store (-1.0f, std::memory_order_release);
        }
        else
        {
            const int remaining = previewEndSample - previewReadPos;
            const int toMix = juce::jmin (numSamples, remaining);
            if (toMix > 0)
            {
                for (int ch = 0; ch < numOutChannels; ++ch)
                {
                    const int srcCh = (ch < renderBuf->getNumChannels()) ? ch : 0;
                    buffer.addFrom (ch, 0, *renderBuf, srcCh, previewReadPos, toMix);
                }
                previewReadPos += toMix;
                previewProgressNorm.store (static_cast<float> (previewReadPos) / static_cast<float> (juce::jmax (1, previewEndSample)),
                                           std::memory_order_release);
            }
            if (previewReadPos >= previewEndSample)
            {
                activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
                previewProgressNorm.store (-1.0f, std::memory_order_release);
            }
        }
    }
    else if (mode == PreviewMode::Raw)
    {
        const auto* rawBuf = renderer.getActiveRawBufferForAudio();
        const int curGen = renderer.getActiveRawGeneration();
        if (rawBuf == nullptr || curGen != previewLastGen || rawBuf->getNumSamples() <= 0)
        {
            activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
            previewProgressNorm.store (-1.0f, std::memory_order_release);
        }
        else
        {
            const int total = rawBuf->getNumSamples();
            const int segLen = juce::jmax (1, previewEndSample - previewStartSample);
            const int fadeSamples = juce::jmin (segLen / 2,
                                                juce::jmax (1, static_cast<int> (std::llround (currentSampleRate * 0.005))));
            const float outGain = outputGainAtomic.load (std::memory_order_acquire);
            const int remaining = previewEndSample - previewReadPos;
            const int toMix = juce::jmin (numSamples, remaining);

            for (int i = 0; i < toMix; ++i)
            {
                const int rel = previewReadPos - previewStartSample;
                float gain = outGain;
                if (rel < fadeSamples)
                    gain *= static_cast<float> (rel) / static_cast<float> (fadeSamples);
                else if (rel >= segLen - fadeSamples)
                    gain *= static_cast<float> (segLen - 1 - rel) / static_cast<float> (fadeSamples);

                for (int ch = 0; ch < numOutChannels; ++ch)
                {
                    const int srcCh = (ch < rawBuf->getNumChannels()) ? ch : 0;
                    buffer.setSample (ch, i, buffer.getSample (ch, i) + rawBuf->getSample (srcCh, previewReadPos) * gain);
                }
                ++previewReadPos;
            }

            previewProgressNorm.store (static_cast<float> (previewReadPos) / static_cast<float> (juce::jmax (1, total)),
                                       std::memory_order_release);

            if (previewReadPos >= previewEndSample)
            {
                activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
                previewProgressNorm.store (-1.0f, std::memory_order_release);
            }
        }
    }
}

void PreVerbAudioProcessor::toggleArm()
{
    const auto cur = renderer.getState();
    if (cur == PluginState::Processing)
        return;

    stopPreview();

    if (cur == PluginState::Armed)
    {
        manualCaptureRequested.store (false, std::memory_order_release);
        armRequested.store (false, std::memory_order_release);
        renderer.setState (renderer.hasCachedDrySlice() ? PluginState::Ready : PluginState::Idle);
    }
    else
    {
        renderer.clearError();
        liveInputPeak.store (0.0f, std::memory_order_release);
        hotInputWarning.store (false, std::memory_order_release);
        manualCaptureRequested.store (false, std::memory_order_release);
        captureHandOffReady.store (false, std::memory_order_release);
        armRequested.store (true, std::memory_order_release);
        renderer.setState (PluginState::Armed);
    }
}

void PreVerbAudioProcessor::triggerManualCaptureNow()
{
    if (renderer.getState() == PluginState::Processing)
        return;

    stopPreview();
    renderer.clearError();
    hotInputWarning.store (false, std::memory_order_release);
    captureHandOffReady.store (false, std::memory_order_release);
    manualCaptureRequested.store (true, std::memory_order_release);
    armRequested.store (true, std::memory_order_release);
    renderer.setState (PluginState::Armed);
}

void PreVerbAudioProcessor::triggerPreviewSwell()
{
    if (renderer.getState() != PluginState::Ready)
        return;

    if (getActivePreviewMode() == PreviewMode::Swell)
        stopPreview();
    else
        requestedPreviewMode.store (static_cast<int> (PreviewMode::Swell), std::memory_order_release);
}

void PreVerbAudioProcessor::triggerPreviewRaw()
{
    if (! renderer.hasCachedDrySlice())
        return;

    if (getActivePreviewMode() == PreviewMode::Raw)
        stopPreview();
    else
        requestedPreviewMode.store (static_cast<int> (PreviewMode::Raw), std::memory_order_release);
}

void PreVerbAudioProcessor::stopPreview() noexcept
{
    requestedPreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
    previewStopRequested.store (true, std::memory_order_release);
}

void PreVerbAudioProcessor::setTrimRange (float startNorm, float endNorm, bool triggerRender)
{
    float s = juce::jlimit (0.0f, 1.0f - kMinTrimSpan, startNorm);
    float e = juce::jlimit (s + kMinTrimSpan, 1.0f, endNorm);

    trimStartNorm.store (s, std::memory_order_release);
    trimEndNorm.store (e, std::memory_order_release);

    if (triggerRender && renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed)
        reRenderPending.store (true, std::memory_order_release);
}

double PreVerbAudioProcessor::getCachedDryDurationMs() const noexcept
{
    const int n = renderer.getCachedDryNumSamples();
    if (n <= 0 || currentSampleRate <= 1000.0)
        return 0.0;
    return (static_cast<double> (n) / currentSampleRate) * 1000.0;
}

int PreVerbAudioProcessor::getActiveLengthIndex() const noexcept
{
    const auto val = apvts.getRawParameterValue (kParamLength)->load (std::memory_order_relaxed);
    return juce::jlimit (0, 4, static_cast<int> (std::llround (val)));
}

void PreVerbAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == kParamSliceMs)
    {
        sliceMsAtomic.store (newValue, std::memory_order_release);
        return;
    }

    if (parameterID == kParamThreshDb)
    {
        threshDbAtomic.store (newValue, std::memory_order_release);
        triggerThresholdLinear.store (juce::Decibels::decibelsToGain (newValue), std::memory_order_release);
        return;
    }

    if (parameterID == kParamOutputDb)
        outputGainAtomic.store (juce::Decibels::decibelsToGain (newValue), std::memory_order_release);

    if (renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed)
        reRenderPending.store (true, std::memory_order_release);
}

void PreVerbAudioProcessor::timerCallback()
{
    if (captureHandOffReady.load (std::memory_order_acquire))
    {
        const int numSamples = captureHandOffSamples.load (std::memory_order_acquire);
        const bool clipped = captureHandOffClipped.load (std::memory_order_acquire);

        juce::AudioBuffer<float> dryCopy;
        if (numSamples > 0)
        {
            dryCopy.setSize (2, numSamples, false, true, false);
            dryCopy.copyFrom (0, 0, stagingCaptureBuffer, 0, 0, numSamples);
            dryCopy.copyFrom (1, 0, stagingCaptureBuffer, 1, 0, numSamples);
        }

        captureHandOffReady.store (false, std::memory_order_release);

        bool hasNonFinite = false;
        for (int ch = 0; ch < dryCopy.getNumChannels() && ! hasNonFinite; ++ch)
        {
            const float* data = dryCopy.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                if (! std::isfinite (data[i]))
                {
                    hasNonFinite = true;
                    break;
                }
            }
        }

        if (numSamples <= 0)
        {
            renderer.setErrorState ("CAPTURE FAILED: SIGNAL TOO QUIET. CHECK ROUTING AND RE-ARM.");
        }
        else if (hasNonFinite)
        {
            renderer.setErrorState ("CAPTURE FAILED: INVALID AUDIO SIGNAL (NAN/INF). CHECK INSERT CHAIN.");
        }
        else
        {
            hotInputWarning.store (clipped, std::memory_order_release);
            trimStartNorm.store (0.0f, std::memory_order_release);
            trimEndNorm.store (1.0f, std::memory_order_release);
            renderer.setDrySliceAndRender (dryCopy, collectRenderParams());
        }
    }

    if (reRenderPending.exchange (false, std::memory_order_acq_rel))
    {
        if (renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed)
            renderer.requestReRender (collectRenderParams());
    }
}

RenderParams PreVerbAudioProcessor::collectRenderParams() const
{
    RenderParams p;
    p.sizePct = apvts.getRawParameterValue (kParamSize)->load (std::memory_order_relaxed);
    p.hpfHz = apvts.getRawParameterValue (kParamHpfHz)->load (std::memory_order_relaxed);
    p.lpfHz = apvts.getRawParameterValue (kParamLpfHz)->load (std::memory_order_relaxed);
    p.curve = apvts.getRawParameterValue (kParamCurve)->load (std::memory_order_relaxed);
    p.lengthIndex = getActiveLengthIndex();
    p.bpm = hostBpm.load (std::memory_order_acquire);
    p.sampleRate = currentSampleRate;
    p.trimStart = trimStartNorm.load (std::memory_order_acquire);
    p.trimEnd = trimEndNorm.load (std::memory_order_acquire);
    p.outputDb = apvts.getRawParameterValue (kParamOutputDb)->load (std::memory_order_relaxed);
    return p;
}

void PreVerbAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PreVerbAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessorEditor* PreVerbAudioProcessor::createEditor()
{
    return new PreVerbAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PreVerbAudioProcessor();
}
