#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

PreVerbAudioProcessor::PreVerbAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.registerBasicFormats();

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
    // Intentionally keep cached source and rendered swell intact for FL Studio Smart Disable.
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

    const float* inL = buffer.getReadPointer (0);
    const float* inR = (numInChannels > 1) ? buffer.getReadPointer (1) : inL;

    // 1. Long Recording push to lock-free FIFO (zero allocations / zero locks).
    const bool recNow = longRecordingActive.load (std::memory_order_acquire);
    if (recNow)
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        recFifo.prepareToWrite (numSamples, start1, size1, start2, size2);
        if (size1 > 0)
        {
            recFifoBuffer.copyFrom (0, start1, inL, size1);
            recFifoBuffer.copyFrom (1, start1, inR, size1);
        }
        if (size2 > 0)
        {
            recFifoBuffer.copyFrom (0, start2, inL + size1, size2);
            recFifoBuffer.copyFrom (1, start2, inR + size1, size2);
        }
        recFifo.finishedWrite (size1 + size2);
    }

    // 2. Pre-roll + Short Capture (ARM / NOW) + Peak Meter.
    const bool armedNow = ! recNow
                          && armRequested.load (std::memory_order_acquire)
                          && (renderer.getState() == PluginState::Armed)
                          && ! captureHandOffReady.load (std::memory_order_acquire);

    const float threshLin = triggerThresholdLinear.load (std::memory_order_acquire);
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

        if (recNow && absPeak >= kHotInputThresholdLinear)
            longRecClipped.store (true, std::memory_order_release);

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

    // 3. Audition playback (Swell, Raw, or Mix = Dry + Swell) with optional LOOP.
    if (previewStopRequested.exchange (false, std::memory_order_acq_rel))
    {
        activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
        previewProgressNorm.store (-1.0f, std::memory_order_release);
    }

    const int reqModeInt = requestedPreviewMode.exchange (static_cast<int> (PreviewMode::None), std::memory_order_acq_rel);
    if (reqModeInt != static_cast<int> (PreviewMode::None))
    {
        const auto reqMode = static_cast<PreviewMode> (reqModeInt);
        const float reqStart = juce::jlimit (0.0f, 0.99f, requestedPreviewStartNorm.load (std::memory_order_acquire));
        const float reqEnd = juce::jlimit (reqStart + 0.002f, 1.0f, requestedPreviewEndNorm.load (std::memory_order_acquire));

        const auto* renderBuf = renderer.getActiveRenderBufferForAudio();
        const auto* rawBuf = renderer.getActiveRawBufferForAudio();

        int total = 0;
        if (reqMode == PreviewMode::Swell && renderBuf != nullptr)
            total = renderBuf->getNumSamples();
        else if (reqMode == PreviewMode::Raw && rawBuf != nullptr)
            total = rawBuf->getNumSamples();
        else if (reqMode == PreviewMode::Mix && rawBuf != nullptr)
            total = rawBuf->getNumSamples();

        if (total > 0)
        {
            previewTotalSamples = total;
            previewStartSample = juce::jlimit (0, total - 1, static_cast<int> (std::llround (reqStart * static_cast<float> (total))));
            previewEndSample = juce::jlimit (previewStartSample + 1, total, static_cast<int> (std::llround (reqEnd * static_cast<float> (total))));
            previewReadPos = previewStartSample;
            previewLastRenderGen = renderer.getActiveRenderGeneration();
            previewLastRawGen = renderer.getActiveRawGeneration();
            previewProgressNorm.store (static_cast<float> (previewReadPos) / static_cast<float> (total), std::memory_order_release);
            activePreviewMode.store (reqModeInt, std::memory_order_release);
        }
    }

    const auto mode = static_cast<PreviewMode> (activePreviewMode.load (std::memory_order_acquire));
    if (mode != PreviewMode::None)
    {
        const auto* renderBuf = renderer.getActiveRenderBufferForAudio();
        const auto* rawBuf = renderer.getActiveRawBufferForAudio();
        const int curRenderGen = renderer.getActiveRenderGeneration();
        const int curRawGen = renderer.getActiveRawGeneration();

        const bool invalidSwell = (mode == PreviewMode::Swell) && (renderBuf == nullptr || curRenderGen != previewLastRenderGen);
        const bool invalidRaw = (mode == PreviewMode::Raw || mode == PreviewMode::Mix) && (rawBuf == nullptr || curRawGen != previewLastRawGen);

        if (invalidSwell || invalidRaw || previewEndSample <= previewStartSample)
        {
            activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
            previewProgressNorm.store (-1.0f, std::memory_order_release);
        }
        else
        {
            const bool shouldLoop = loopEnabled.load (std::memory_order_acquire);
            const float outGain = outputGainAtomic.load (std::memory_order_acquire);
            const int segLen = juce::jmax (1, previewEndSample - previewStartSample);
            const int fadeSamples = juce::jmin (segLen / 2,
                                                juce::jmax (1, static_cast<int> (std::llround (currentSampleRate * 0.005))));
            const bool canOverlaySwell = (mode == PreviewMode::Mix)
                                         && (renderBuf != nullptr)
                                         && (curRenderGen == previewLastRenderGen)
                                         && (renderBuf->getNumSamples() == rawBuf->getNumSamples());

            for (int i = 0; i < numSamples; ++i)
            {
                if (previewReadPos >= previewEndSample)
                {
                    if (shouldLoop)
                    {
                        previewReadPos = previewStartSample;
                    }
                    else
                    {
                        activePreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
                        previewProgressNorm.store (-1.0f, std::memory_order_release);
                        break;
                    }
                }

                const int rel = previewReadPos - previewStartSample;
                float edgeFade = 1.0f;
                if (rel < fadeSamples)
                    edgeFade = static_cast<float> (rel) / static_cast<float> (fadeSamples);
                else if (rel >= segLen - fadeSamples)
                    edgeFade = static_cast<float> (segLen - 1 - rel) / static_cast<float> (fadeSamples);

                for (int ch = 0; ch < numOutChannels; ++ch)
                {
                    float sampleAdd = 0.0f;
                    if (mode == PreviewMode::Swell)
                    {
                        const int srcCh = (ch < renderBuf->getNumChannels()) ? ch : 0;
                        sampleAdd = renderBuf->getSample (srcCh, previewReadPos);
                    }
                    else if (mode == PreviewMode::Raw)
                    {
                        const int srcCh = (ch < rawBuf->getNumChannels()) ? ch : 0;
                        sampleAdd = rawBuf->getSample (srcCh, previewReadPos) * outGain * edgeFade;
                    }
                    else if (mode == PreviewMode::Mix)
                    {
                        const int srcCh = (ch < rawBuf->getNumChannels()) ? ch : 0;
                        sampleAdd = rawBuf->getSample (srcCh, previewReadPos) * outGain * edgeFade;
                        if (canOverlaySwell)
                        {
                            const int wCh = (ch < renderBuf->getNumChannels()) ? ch : 0;
                            sampleAdd += renderBuf->getSample (wCh, previewReadPos) * edgeFade;
                        }
                    }
                    buffer.setSample (ch, i, buffer.getSample (ch, i) + sampleAdd);
                }

                ++previewReadPos;
            }

            if (activePreviewMode.load (std::memory_order_acquire) != static_cast<int> (PreviewMode::None))
                previewProgressNorm.store (static_cast<float> (previewReadPos) / static_cast<float> (juce::jmax (1, previewTotalSamples)),
                                           std::memory_order_release);
        }
    }
}

void PreVerbAudioProcessor::toggleArm()
{
    if (longRecordingActive.load (std::memory_order_acquire))
        toggleLongRecord();

    const auto cur = renderer.getState();
    if (cur == PluginState::Processing)
        return;

    stopPreview();

    if (cur == PluginState::Armed)
    {
        manualCaptureRequested.store (false, std::memory_order_release);
        armRequested.store (false, std::memory_order_release);
        renderer.setState (renderer.hasRenderedSwell() ? PluginState::Ready : PluginState::Idle);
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
    if (longRecordingActive.load (std::memory_order_acquire))
        toggleLongRecord();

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

void PreVerbAudioProcessor::toggleLongRecord()
{
    if (renderer.getState() == PluginState::Processing)
        return;

    stopPreview();

    if (longRecordingActive.load (std::memory_order_acquire))
    {
        finishLongRecording();
    }
    else
    {
        armRequested.store (false, std::memory_order_release);
        manualCaptureRequested.store (false, std::memory_order_release);
        renderer.clearError();
        hotInputWarning.store (false, std::memory_order_release);
        longRecClipped.store (false, std::memory_order_release);
        recFifo.reset();
        longRecAccumL.clear();
        longRecAccumR.clear();
        longRecAccumL.reserve (static_cast<size_t> (currentSampleRate * 15.0));
        longRecAccumR.reserve (static_cast<size_t> (currentSampleRate * 15.0));
        longRecSamplesCollected.store (0, std::memory_order_release);
        longRecordingActive.store (true, std::memory_order_release);
        renderer.setState (PluginState::Recording);
    }
}

void PreVerbAudioProcessor::finishLongRecording()
{
    longRecordingActive.store (false, std::memory_order_release);

    // Drain any remaining samples from FIFO.
    const int ready = recFifo.getNumReady();
    if (ready > 0)
    {
        int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
        recFifo.prepareToRead (ready, s1, n1, s2, n2);
        if (n1 > 0)
        {
            const float* pL = recFifoBuffer.getReadPointer (0, s1);
            const float* pR = recFifoBuffer.getReadPointer (1, s1);
            longRecAccumL.insert (longRecAccumL.end(), pL, pL + n1);
            longRecAccumR.insert (longRecAccumR.end(), pR, pR + n1);
        }
        if (n2 > 0)
        {
            const float* pL = recFifoBuffer.getReadPointer (0, s2);
            const float* pR = recFifoBuffer.getReadPointer (1, s2);
            longRecAccumL.insert (longRecAccumL.end(), pL, pL + n2);
            longRecAccumR.insert (longRecAccumR.end(), pR, pR + n2);
        }
        recFifo.finishedRead (n1 + n2);
    }

    const int total = static_cast<int> (longRecAccumL.size());
    if (total < 64)
    {
        renderer.setErrorState ("RECORDING TOO SHORT. PRESS REC AND PLAY AUDIO.");
        return;
    }

    juce::AudioBuffer<float> recBuf (2, total);
    std::copy (longRecAccumL.begin(), longRecAccumL.end(), recBuf.getWritePointer (0));
    std::copy (longRecAccumR.begin(), longRecAccumR.end(), recBuf.getWritePointer (1));
    longRecAccumL.clear();
    longRecAccumR.clear();

    hotInputWarning.store (longRecClipped.load (std::memory_order_acquire), std::memory_order_release);
    timelineMode.store (true, std::memory_order_release);
    {
        const juce::ScopedLock sl (blockLock);
        blocks.clear();
        undoStack.clear();
        redoStack.clear();
        selectedBlockIndex.store (-1, std::memory_order_release);
        syncBlockAtomicsLocked();
    }

    renderer.setSourceAudioOnly (recBuf);
}

double PreVerbAudioProcessor::getLongRecordSeconds() const noexcept
{
    const int n = longRecSamplesCollected.load (std::memory_order_acquire);
    return (currentSampleRate > 1000.0) ? (static_cast<double> (n) / currentSampleRate) : 0.0;
}

bool PreVerbAudioProcessor::loadAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    if (longRecordingActive.load (std::memory_order_acquire))
        longRecordingActive.store (false, std::memory_order_release);

    stopPreview();

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels <= 0)
    {
        renderer.setErrorState ("UNSUPPORTED AUDIO FILE. DROP WAV, MP3, FLAC, OR AIFF.");
        return false;
    }

    const double srcRate = (reader->sampleRate > 1000.0) ? reader->sampleRate : currentSampleRate;
    const int maxSrcSamples = static_cast<int> (std::llround (kMaxLongRecordSeconds * srcRate));
    const int numSrcSamples = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples, maxSrcSamples));
    const int numSrcCh = static_cast<int> (juce::jmin<unsigned int> (reader->numChannels, 2u));

    juce::AudioBuffer<float> rawFile (numSrcCh, numSrcSamples);
    reader->read (&rawFile, 0, numSrcSamples, 0, true, numSrcCh > 1);

    juce::AudioBuffer<float> stereoFile (2, numSrcSamples);
    stereoFile.copyFrom (0, 0, rawFile, 0, 0, numSrcSamples);
    stereoFile.copyFrom (1, 0, rawFile, (numSrcCh > 1) ? 1 : 0, 0, numSrcSamples);

    // Resample to host sample rate if needed.
    juce::AudioBuffer<float> finalBuf;
    if (std::abs (srcRate - currentSampleRate) > 1.0)
    {
        const double ratio = srcRate / currentSampleRate;
        const int dstSamples = juce::jmax (64, static_cast<int> (std::llround (static_cast<double> (numSrcSamples) / ratio)));
        finalBuf.setSize (2, dstSamples, false, true, false);
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::LagrangeInterpolator interp;
            interp.reset();
            interp.process (ratio, stereoFile.getReadPointer (ch), finalBuf.getWritePointer (ch), dstSamples);
        }
    }
    else
    {
        finalBuf = std::move (stereoFile);
    }

    const float peak = finalBuf.getMagnitude (0, finalBuf.getNumSamples());
    hotInputWarning.store (peak >= kHotInputThresholdLinear, std::memory_order_release);
    timelineMode.store (true, std::memory_order_release);

    {
        const juce::ScopedLock sl (blockLock);
        blocks.clear();
        undoStack.clear();
        redoStack.clear();
        selectedBlockIndex.store (-1, std::memory_order_release);
        syncBlockAtomicsLocked();
    }

    renderer.setSourceAudioOnly (finalBuf);
    return true;
}

void PreVerbAudioProcessor::triggerPreview (PreviewMode mode, float startNorm, float endNorm)
{
    if (mode == PreviewMode::None)
    {
        stopPreview();
        return;
    }

    if (getActivePreviewMode() == mode)
    {
        stopPreview();
        return;
    }

    if (mode == PreviewMode::Swell && ! renderer.hasRenderedSwell())
        return;
    if ((mode == PreviewMode::Raw || mode == PreviewMode::Mix) && ! renderer.hasCachedDrySlice())
        return;

    requestedPreviewStartNorm.store (juce::jlimit (0.0f, 0.99f, startNorm), std::memory_order_release);
    requestedPreviewEndNorm.store (juce::jlimit (0.01f, 1.0f, endNorm), std::memory_order_release);
    requestedPreviewMode.store (static_cast<int> (mode), std::memory_order_release);
}

void PreVerbAudioProcessor::stopPreview() noexcept
{
    requestedPreviewMode.store (static_cast<int> (PreviewMode::None), std::memory_order_release);
    previewStopRequested.store (true, std::memory_order_release);
}

void PreVerbAudioProcessor::pushUndoSnapshotLocked()
{
    undoStack.push_back (blocks);
    if (undoStack.size() > 30)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void PreVerbAudioProcessor::syncBlockAtomicsLocked()
{
    blockCountAtomic.store (static_cast<int> (blocks.size()), std::memory_order_release);
    blocksGen.fetch_add (1, std::memory_order_release);
    if (! blocks.empty())
    {
        trimStartNorm.store (blocks[0].startNorm, std::memory_order_release);
        trimEndNorm.store (blocks[0].endNorm, std::memory_order_release);
    }
    else
    {
        trimStartNorm.store (0.0f, std::memory_order_release);
        trimEndNorm.store (1.0f, std::memory_order_release);
    }
}

std::vector<SwellBlock> PreVerbAudioProcessor::getBlocks() const
{
    const juce::ScopedLock sl (blockLock);
    return blocks;
}

int PreVerbAudioProcessor::addBlock (float startNorm, float endNorm)
{
    float s = juce::jlimit (0.0f, 1.0f - kMinBlockSpan, juce::jmin (startNorm, endNorm));
    float e = juce::jlimit (s + kMinBlockSpan, 1.0f, juce::jmax (startNorm, endNorm));

    int newIndex = -1;
    {
        const juce::ScopedLock sl (blockLock);
        pushUndoSnapshotLocked();
        blocks.push_back ({ s, e });
        newIndex = static_cast<int> (blocks.size()) - 1;
        selectedBlockIndex.store (newIndex, std::memory_order_release);
        syncBlockAtomicsLocked();
    }

    if (renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed && ! longRecordingActive.load())
        reRenderPending.store (true, std::memory_order_release);

    return newIndex;
}

void PreVerbAudioProcessor::updateBlock (int index, float startNorm, float endNorm, bool triggerRender)
{
    float s = juce::jlimit (0.0f, 1.0f - kMinBlockSpan, juce::jmin (startNorm, endNorm));
    float e = juce::jlimit (s + kMinBlockSpan, 1.0f, juce::jmax (startNorm, endNorm));

    {
        const juce::ScopedLock sl (blockLock);
        if (index < 0 || index >= static_cast<int> (blocks.size()))
            return;
        if (triggerRender)
            pushUndoSnapshotLocked();
        blocks[static_cast<size_t> (index)] = { s, e };
        syncBlockAtomicsLocked();
    }

    if (triggerRender && renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed && ! longRecordingActive.load())
        reRenderPending.store (true, std::memory_order_release);
}

void PreVerbAudioProcessor::removeBlock (int index)
{
    bool isEmptyNow = false;
    {
        const juce::ScopedLock sl (blockLock);
        if (index < 0 || index >= static_cast<int> (blocks.size()))
            return;
        pushUndoSnapshotLocked();
        blocks.erase (blocks.begin() + index);
        if (selectedBlockIndex.load() >= static_cast<int> (blocks.size()))
            selectedBlockIndex.store (static_cast<int> (blocks.size()) - 1, std::memory_order_release);
        isEmptyNow = blocks.empty();
        syncBlockAtomicsLocked();
    }

    if (isEmptyNow)
    {
        stopPreview();
        renderer.clearRenderedSwell();
        renderer.setState (PluginState::Idle);
    }
    else if (renderer.hasCachedDrySlice())
    {
        reRenderPending.store (true, std::memory_order_release);
    }
}

void PreVerbAudioProcessor::clearBlocks()
{
    {
        const juce::ScopedLock sl (blockLock);
        if (blocks.empty())
            return;
        pushUndoSnapshotLocked();
        blocks.clear();
        selectedBlockIndex.store (-1, std::memory_order_release);
        syncBlockAtomicsLocked();
    }
    stopPreview();
    renderer.clearRenderedSwell();
    renderer.setState (PluginState::Idle);
}

void PreVerbAudioProcessor::undoBlocks()
{
    bool isEmptyNow = false;
    {
        const juce::ScopedLock sl (blockLock);
        if (undoStack.empty())
            return;
        redoStack.push_back (blocks);
        blocks = std::move (undoStack.back());
        undoStack.pop_back();
        if (selectedBlockIndex.load() >= static_cast<int> (blocks.size()))
            selectedBlockIndex.store (static_cast<int> (blocks.size()) - 1, std::memory_order_release);
        isEmptyNow = blocks.empty();
        syncBlockAtomicsLocked();
    }

    if (isEmptyNow)
    {
        stopPreview();
        renderer.clearRenderedSwell();
        renderer.setState (PluginState::Idle);
    }
    else if (renderer.hasCachedDrySlice())
    {
        reRenderPending.store (true, std::memory_order_release);
    }
}

void PreVerbAudioProcessor::redoBlocks()
{
    bool isEmptyNow = false;
    {
        const juce::ScopedLock sl (blockLock);
        if (redoStack.empty())
            return;
        undoStack.push_back (blocks);
        blocks = std::move (redoStack.back());
        redoStack.pop_back();
        if (selectedBlockIndex.load() >= static_cast<int> (blocks.size()))
            selectedBlockIndex.store (static_cast<int> (blocks.size()) - 1, std::memory_order_release);
        isEmptyNow = blocks.empty();
        syncBlockAtomicsLocked();
    }

    if (isEmptyNow)
    {
        stopPreview();
        renderer.clearRenderedSwell();
        renderer.setState (PluginState::Idle);
    }
    else if (renderer.hasCachedDrySlice())
    {
        reRenderPending.store (true, std::memory_order_release);
    }
}

bool PreVerbAudioProcessor::canUndo() const
{
    const juce::ScopedLock sl (blockLock);
    return ! undoStack.empty();
}

bool PreVerbAudioProcessor::canRedo() const
{
    const juce::ScopedLock sl (blockLock);
    return ! redoStack.empty();
}

void PreVerbAudioProcessor::setTrimRange (float startNorm, float endNorm, bool triggerRender)
{
    float s = juce::jlimit (0.0f, 1.0f - kMinBlockSpan, startNorm);
    float e = juce::jlimit (s + kMinBlockSpan, 1.0f, endNorm);

    {
        const juce::ScopedLock sl (blockLock);
        if (blocks.empty())
            blocks.push_back ({ s, e });
        else
            blocks[0] = { s, e };
        syncBlockAtomicsLocked();
    }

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

    if (renderer.hasCachedDrySlice()
        && renderer.getState() != PluginState::Armed
        && ! longRecordingActive.load (std::memory_order_acquire)
        && (! timelineMode.load (std::memory_order_acquire) || blockCountAtomic.load (std::memory_order_acquire) > 0))
    {
        reRenderPending.store (true, std::memory_order_release);
    }
}

void PreVerbAudioProcessor::timerCallback()
{
    // 1. Drain long REC FIFO into growable message-thread accumulator.
    if (longRecordingActive.load (std::memory_order_acquire))
    {
        const int ready = recFifo.getNumReady();
        if (ready > 0)
        {
            int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
            recFifo.prepareToRead (ready, s1, n1, s2, n2);
            if (n1 > 0)
            {
                const float* pL = recFifoBuffer.getReadPointer (0, s1);
                const float* pR = recFifoBuffer.getReadPointer (1, s1);
                longRecAccumL.insert (longRecAccumL.end(), pL, pL + n1);
                longRecAccumR.insert (longRecAccumR.end(), pR, pR + n1);
            }
            if (n2 > 0)
            {
                const float* pL = recFifoBuffer.getReadPointer (0, s2);
                const float* pR = recFifoBuffer.getReadPointer (1, s2);
                longRecAccumL.insert (longRecAccumL.end(), pL, pL + n2);
                longRecAccumR.insert (longRecAccumR.end(), pR, pR + n2);
            }
            recFifo.finishedRead (n1 + n2);
            longRecSamplesCollected.store (static_cast<int> (longRecAccumL.size()), std::memory_order_release);

            const int maxSamples = static_cast<int> (std::llround (kMaxLongRecordSeconds * currentSampleRate));
            if (static_cast<int> (longRecAccumL.size()) >= maxSamples)
                finishLongRecording();
        }
        return;
    }

    // 2. Handle short capture handoff (ARM / NOW).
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
            timelineMode.store (false, std::memory_order_release);
            {
                const juce::ScopedLock sl (blockLock);
                blocks.clear();
                blocks.push_back ({ 0.0f, 1.0f });
                undoStack.clear();
                redoStack.clear();
                selectedBlockIndex.store (0, std::memory_order_release);
                syncBlockAtomicsLocked();
            }
            renderer.setDrySliceAndRender (dryCopy, collectRenderParams());
        }
    }

    // 3. Re-render when parameters or blocks changed.
    if (reRenderPending.exchange (false, std::memory_order_acq_rel))
    {
        if (renderer.hasCachedDrySlice() && renderer.getState() != PluginState::Armed)
        {
            auto params = collectRenderParams();
            if (! params.timelineMode || ! params.blocks.empty())
                renderer.requestReRender (params);
        }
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
    p.timelineMode = timelineMode.load (std::memory_order_acquire);
    p.blocks = getBlocks();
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
