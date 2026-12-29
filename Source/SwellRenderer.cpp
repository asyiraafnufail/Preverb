#include "SwellRenderer.h"
#include <cmath>
#include <algorithm>
#include <vector>

SwellRenderer::SwellRenderer()
    : juce::Thread ("PreVerb SwellRenderer")
{
    startThread (juce::Thread::Priority::normal);
}

SwellRenderer::~SwellRenderer()
{
    signalThreadShouldExit();
    notify();
    stopThread (3000);
}

double SwellRenderer::beatsForLengthIndex (int index) noexcept
{
    static constexpr double kBeats[] = { 0.5, 1.0, 2.0, 4.0, 8.0 };
    const int clamped = juce::jlimit (0, 4, index);
    return kBeats[clamped];
}

int SwellRenderer::computeTargetSamples (int lengthIndex, double bpm, double sampleRate) noexcept
{
    const double safeBpm = (bpm > 1.0 && std::isfinite (bpm)) ? bpm : 120.0;
    const double safeSr = (sampleRate > 1000.0 && std::isfinite (sampleRate)) ? sampleRate : 44100.0;
    const double beats = beatsForLengthIndex (lengthIndex);
    const double seconds = (60.0 / safeBpm) * beats;
    return juce::jmax (64, static_cast<int> (std::llround (seconds * safeSr)));
}

std::array<float, SwellRenderer::kNumWaveformPeaks> SwellRenderer::computePeaks (const juce::AudioBuffer<float>& buffer) noexcept
{
    std::array<float, kNumWaveformPeaks> out {};
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0)
        return out;

    for (size_t bin = 0; bin < kNumWaveformPeaks; ++bin)
    {
        const int start = static_cast<int> ((static_cast<double> (bin) * numSamples) / static_cast<double> (kNumWaveformPeaks));
        const int end = juce::jmax (start + 1,
                                    static_cast<int> ((static_cast<double> (bin + 1) * numSamples) / static_cast<double> (kNumWaveformPeaks)));
        const int clampedEnd = juce::jmin (end, numSamples);
        float maxAbs = 0.0f;
        for (int s = start; s < clampedEnd; ++s)
        {
            float v = std::abs (buffer.getSample (0, s));
            if (numCh > 1)
                v = juce::jmax (v, std::abs (buffer.getSample (1, s)));
            if (v > maxAbs)
                maxAbs = v;
        }
        out[bin] = juce::jlimit (0.0f, 1.0f, maxAbs);
    }

    return out;
}

juce::File SwellRenderer::getDefaultBouncesDir()
{
#if JUCE_WINDOWS
    const auto localAppData = juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", "");
    if (localAppData.isNotEmpty())
        return juce::File (localAppData).getChildFile ("PreVerb").getChildFile ("Bounces");
#endif
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("PreVerb")
        .getChildFile ("Bounces");
}

void SwellRenderer::pruneOldBounces (const juce::File& bounceDir, int maxFilesToKeep)
{
    if (! bounceDir.isDirectory() || maxFilesToKeep < 0)
        return;

    auto files = bounceDir.findChildFiles (juce::File::findFiles, false, "PreVerb_*.wav");
    if (files.size() <= maxFilesToKeep)
        return;

    struct FileAgeComparator
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            const auto ta = a.getLastModificationTime().toMilliseconds();
            const auto tb = b.getLastModificationTime().toMilliseconds();
            if (ta > tb) return -1;
            if (ta < tb) return 1;
            return b.getFileName().compareNatural (a.getFileName());
        }
    };

    FileAgeComparator comparator;
    files.sort (comparator);

    for (int i = maxFilesToKeep; i < files.size(); ++i)
        files.getReference (i).deleteFile();
}

bool SwellRenderer::writeWavFile (const juce::AudioBuffer<float>& buffer,
                                  double sampleRate,
                                  const juce::File& targetFile,
                                  juce::String& outError)
{
    auto parent = targetFile.getParentDirectory();
    if (! parent.exists())
    {
        auto res = parent.createDirectory();
        if (res.failed())
        {
            outError = "EXPORT FAILED: CHECK %LOCALAPPDATA%\\PreVerb\\Bounces\\.";
            return false;
        }
    }

    if (targetFile.existsAsFile())
        targetFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream (targetFile.createOutputStream());
    if (stream == nullptr || stream->failedToOpen())
    {
        outError = "EXPORT FAILED: CHECK %LOCALAPPDATA%\\PreVerb\\Bounces\\.";
        return false;
    }

    juce::WavAudioFormat wavFormat;
    juce::StringPairArray metadata;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wavFormat.createWriterFor (stream.get(),
                                   sampleRate,
                                   static_cast<unsigned int> (buffer.getNumChannels()),
                                   32,
                                   metadata,
                                   0));
    if (writer == nullptr)
    {
        outError = "EXPORT FAILED: CHECK %LOCALAPPDATA%\\PreVerb\\Bounces\\.";
        return false;
    }

    stream.release();

    const bool wrote = writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    writer.reset();

    if (! wrote || ! targetFile.existsAsFile())
    {
        outError = "EXPORT FAILED: CHECK %LOCALAPPDATA%\\PreVerb\\Bounces\\.";
        return false;
    }

    return true;
}

bool SwellRenderer::renderSingleBlockBuffer (const juce::AudioBuffer<float>& drySlice,
                                             int startSample,
                                             int endSample,
                                             const RenderParams& params,
                                             juce::AudioBuffer<float>& outBuffer,
                                             juce::String& outError)
{
    const int fullDrySamples = drySlice.getNumSamples();
    if (fullDrySamples <= 0 || drySlice.getNumChannels() <= 0)
    {
        outError = "CAPTURE FAILED: SIGNAL TOO QUIET. CHECK ROUTING AND RE-ARM.";
        return false;
    }

    const int s0 = juce::jlimit (0, fullDrySamples - 1, startSample);
    const int s1 = juce::jlimit (s0 + 1, fullDrySamples, endSample);
    const int drySamples = s1 - s0;

    const double sampleRate = (params.sampleRate > 1000.0) ? params.sampleRate : 44100.0;
    const int targetSamples = computeTargetSamples (params.lengthIndex, params.bpm, sampleRate);

    // Ensure enough tail room for the reverb decay and pre-delay latency trim before reversal.
    const int extraHeadroom = static_cast<int> (std::llround (sampleRate * 0.25));
    const int tailSamples = juce::jmax (targetSamples + extraHeadroom, static_cast<int> (std::llround (sampleRate * 4.0)));
    const int workSamples = drySamples + tailSamples;

    // 1. 100% Wet Reverb.
    juce::AudioBuffer<float> workBuffer (2, workSamples);
    workBuffer.clear();

    for (int ch = 0; ch < 2; ++ch)
    {
        const int srcCh = (ch < drySlice.getNumChannels()) ? ch : 0;
        workBuffer.copyFrom (ch, 0, drySlice, srcCh, s0, drySamples);
    }

    juce::dsp::Reverb::Parameters reverbParams;
    const float sizeNorm = juce::jlimit (0.0f, 1.0f, params.sizePct / 100.0f);
    reverbParams.roomSize = 0.50f + 0.49f * sizeNorm;
    reverbParams.damping = kReverbDamping;
    reverbParams.wetLevel = 1.0f;
    reverbParams.dryLevel = 0.0f;
    reverbParams.width = 1.0f;
    reverbParams.freezeMode = 0.0f;

    juce::dsp::Reverb reverb;
    reverb.setParameters (reverbParams);
    reverb.prepare ({ sampleRate, static_cast<juce::uint32> (juce::jmin (workSamples, 512)), 2u });
    reverb.reset();

    constexpr int kChunk = 512;
    for (int pos = 0; pos < workSamples; pos += kChunk)
    {
        const int n = juce::jmin (kChunk, workSamples - pos);
        float* ptrs[2] = { workBuffer.getWritePointer (0, pos), workBuffer.getWritePointer (1, pos) };
        juce::dsp::AudioBlock<float> block (ptrs, 2, static_cast<size_t> (n));
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        reverb.process (ctx);
    }

    // 2. Reverse stereo buffer sample-by-sample.
    for (int ch = 0; ch < 2; ++ch)
    {
        float* data = workBuffer.getWritePointer (ch);
        std::reverse (data, data + workSamples);
    }

    // Trim trailing silence caused by Freeverb comb/allpass pre-delay latency reversing to the end.
    const float maxWet = workBuffer.getMagnitude (0, workSamples);
    if (! std::isfinite (maxWet) || maxWet < 1.0e-6f)
    {
        outError = "CAPTURE FAILED: SIGNAL TOO QUIET. CHECK ROUTING AND RE-ARM.";
        return false;
    }

    const float onsetThresh = maxWet * 0.05f;
    int activeEnd = workSamples;
    for (int i = workSamples - 1; i >= 0; --i)
    {
        const float a = juce::jmax (std::abs (workBuffer.getSample (0, i)),
                                    std::abs (workBuffer.getSample (1, i)));
        if (a >= onsetThresh)
        {
            activeEnd = juce::jlimit (1, workSamples, i + 1);
            break;
        }
    }

    // 3. Trim/Pad to host BPM-synced LENGTH (ending at activeEnd so peak lands right at vocal onset).
    outBuffer.setSize (2, targetSamples, false, true, false);
    outBuffer.clear();

    if (activeEnd >= targetSamples)
    {
        const int srcStart = activeEnd - targetSamples;
        for (int ch = 0; ch < 2; ++ch)
            outBuffer.copyFrom (ch, 0, workBuffer, ch, srcStart, targetSamples);
    }
    else
    {
        const int dstStart = targetSamples - activeEnd;
        for (int ch = 0; ch < 2; ++ch)
            outBuffer.copyFrom (ch, dstStart, workBuffer, ch, 0, activeEnd);
    }

    // 4. Zero-phase RMS envelope-guided swell shaping (CURVE: 0% early full-bar .. 100% late rush).
    {
        const int smoothWin = juce::jmax (16, static_cast<int> (std::llround (sampleRate * 0.060)));
        const float alpha = 1.0f / static_cast<float> (smoothWin);

        std::vector<float> env (static_cast<size_t> (targetSamples), 0.0f);
        float acc = 0.0f;
        for (int i = 0; i < targetSamples; ++i)
        {
            const float l = outBuffer.getSample (0, i);
            const float r = outBuffer.getSample (1, i);
            const float power = 0.5f * (l * l + r * r);
            acc += alpha * (power - acc);
            env[static_cast<size_t> (i)] = acc;
        }

        acc = 0.0f;
        float maxEnv = 0.0f;
        for (int i = targetSamples - 1; i >= 0; --i)
        {
            acc += alpha * (env[static_cast<size_t> (i)] - acc);
            const float rms = std::sqrt (juce::jmax (0.0f, acc));
            env[static_cast<size_t> (i)] = rms;
            if (rms > maxEnv)
                maxEnv = rms;
        }

        const float clampedCurve = juce::jlimit (0.0f, 1.0f, params.curve);
        const float exponent = 0.55f + clampedCurve * 2.25f;
        const float denom = static_cast<float> (juce::jmax (1, targetSamples - 1));
        const float safeMaxEnv = juce::jmax (1.0e-6f, maxEnv);

        for (int i = 0; i < targetSamples; ++i)
        {
            const float t = static_cast<float> (i) / denom;
            const float desiredAmp = std::pow (t, exponent);
            const float normEnv = juce::jmax (1.0e-4f, env[static_cast<size_t> (i)] / safeMaxEnv);
            const float gain = juce::jmin (desiredAmp / normEnv, desiredAmp * 16.0f);
            outBuffer.setSample (0, i, outBuffer.getSample (0, i) * gain);
            outBuffer.setSample (1, i, outBuffer.getSample (1, i) * gain);
        }
    }

    // 5. High-pass & Low-pass filters.
    const float hpf = juce::jlimit (20.0f, 1000.0f, params.hpfHz);
    const float lpf = juce::jlimit (1000.0f, static_cast<float> (juce::jmin (20000.0, sampleRate * 0.49)), params.lpfHz);

    juce::dsp::ProcessSpec filterSpec { sampleRate, static_cast<juce::uint32> (juce::jmin (targetSamples, kChunk)), 2u };
    juce::dsp::StateVariableTPTFilter<float> hpfFilter;
    juce::dsp::StateVariableTPTFilter<float> lpfFilter;

    hpfFilter.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    hpfFilter.setCutoffFrequency (hpf);
    hpfFilter.prepare (filterSpec);
    hpfFilter.reset();

    lpfFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    lpfFilter.setCutoffFrequency (lpf);
    lpfFilter.prepare (filterSpec);
    lpfFilter.reset();

    for (int pos = 0; pos < targetSamples; pos += kChunk)
    {
        const int n = juce::jmin (kChunk, targetSamples - pos);
        float* ptrs[2] = { outBuffer.getWritePointer (0, pos), outBuffer.getWritePointer (1, pos) };
        juce::dsp::AudioBlock<float> block (ptrs, 2, static_cast<size_t> (n));
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        hpfFilter.process (ctx);
        lpfFilter.process (ctx);
    }

    // 6. Peak normalize (-1.0 dBTP ceiling) then apply OUT volume trim (-24..0 dB).
    const float peak = outBuffer.getMagnitude (0, targetSamples);
    if (! std::isfinite (peak) || peak < 1.0e-6f)
    {
        outError = "CAPTURE FAILED: SIGNAL TOO QUIET. CHECK ROUTING AND RE-ARM.";
        return false;
    }

    const float outGain = juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 0.0f, params.outputDb));
    outBuffer.applyGain ((kNormalizeCeiling / peak) * outGain);

    // 7. Micro fade-in/out (5 ms) to prevent clicks.
    const int fadeSamples = juce::jmin (targetSamples / 2,
                                        juce::jmax (1, static_cast<int> (std::llround (sampleRate * (kMicroFadeMs / 1000.0)))));
    for (int i = 0; i < fadeSamples; ++i)
    {
        const float fadeGain = static_cast<float> (i) / static_cast<float> (fadeSamples);
        for (int ch = 0; ch < 2; ++ch)
        {
            outBuffer.setSample (ch, i, outBuffer.getSample (ch, i) * fadeGain);
            const int endIdx = targetSamples - 1 - i;
            outBuffer.setSample (ch, endIdx, outBuffer.getSample (ch, endIdx) * fadeGain);
        }
    }

    return true;
}

RenderResult SwellRenderer::renderSwell (const juce::AudioBuffer<float>& drySlice,
                                         const RenderParams& params,
                                         const juce::File& bounceDirOverride)
{
    RenderResult result;
    const int fullDrySamples = drySlice.getNumSamples();
    if (fullDrySamples <= 0 || drySlice.getNumChannels() <= 0)
    {
        result.errorMessage = "CAPTURE FAILED: SIGNAL TOO QUIET. CHECK ROUTING AND RE-ARM.";
        return result;
    }

    const float tStart = juce::jlimit (0.0f, 1.0f, params.trimStart);
    const float tEnd = juce::jlimit (0.0f, 1.0f, params.trimEnd);
    const int startSample = juce::jlimit (0, fullDrySamples - 1,
                                          static_cast<int> (std::llround (tStart * static_cast<float> (fullDrySamples))));
    const int endSample = juce::jlimit (startSample + 1, fullDrySamples,
                                        static_cast<int> (std::llround (tEnd * static_cast<float> (fullDrySamples))));

    juce::AudioBuffer<float> outBuffer;
    juce::String err;
    if (! renderSingleBlockBuffer (drySlice, startSample, endSample, params, outBuffer, err))
    {
        result.errorMessage = err;
        return result;
    }

    result.peaks = computePeaks (outBuffer);

    const double sampleRate = (params.sampleRate > 1000.0) ? params.sampleRate : 44100.0;
    const auto now = juce::Time::getCurrentTime();
    const auto stamp = now.formatted ("%Y%m%d_%H%M%S_") + juce::String (now.getMilliseconds()).paddedLeft ('0', 3);
    const auto bounceDir = bounceDirOverride.getFullPathName().isNotEmpty()
                               ? bounceDirOverride
                               : getDefaultBouncesDir();
    const auto wavFile = bounceDir.getChildFile ("PreVerb_" + stamp + ".wav");

    juce::String writeError;
    if (! writeWavFile (outBuffer, sampleRate, wavFile, writeError))
    {
        result.errorMessage = writeError;
        return result;
    }

    if (bounceDirOverride.getFullPathName().isEmpty())
        pruneOldBounces (bounceDir, kDefaultMaxBounceFiles);

    result.buffer = std::move (outBuffer);
    result.exportedFile = wavFile;
    result.success = true;
    return result;
}

RenderResult SwellRenderer::renderTimeline (const juce::AudioBuffer<float>& sourceAudio,
                                            const RenderParams& params,
                                            const juce::File& bounceDirOverride)
{
    RenderResult result;

    const int totalSamples = sourceAudio.getNumSamples();
    if (totalSamples <= 0 || sourceAudio.getNumChannels() <= 0)
    {
        result.errorMessage = "NO SOURCE AUDIO. DRAG A FILE OR RECORD FIRST.";
        return result;
    }

    if (params.blocks.empty())
    {
        result.errorMessage = "DRAW A BLOCK ON THE WAVEFORM TO RENDER SWELLS.";
        return result;
    }

    const double sampleRate = (params.sampleRate > 1000.0) ? params.sampleRate : 44100.0;
    juce::AudioBuffer<float> timelineOut (2, totalSamples);
    timelineOut.clear();

    int renderedBlocks = 0;
    juce::String lastBlockErr;

    for (const auto& block : params.blocks)
    {
        const float bStart = juce::jlimit (0.0f, 1.0f, block.startNorm);
        const float bEnd = juce::jlimit (0.0f, 1.0f, block.endNorm);
        if (bEnd <= bStart)
            continue;

        const int startSample = juce::jlimit (0, totalSamples - 1,
                                              static_cast<int> (std::llround (bStart * static_cast<float> (totalSamples))));
        const int endSample = juce::jlimit (startSample + 1, totalSamples,
                                            static_cast<int> (std::llround (bEnd * static_cast<float> (totalSamples))));

        juce::AudioBuffer<float> singleSwell;
        juce::String err;
        if (! renderSingleBlockBuffer (sourceAudio, startSample, endSample, params, singleSwell, err))
        {
            lastBlockErr = err;
            continue;
        }

        // Place singleSwell so its peak ends right at startSample (the vocal onset of this block).
        const int swellLen = singleSwell.getNumSamples();
        const int dstEnd = startSample;
        const int dstStart = dstEnd - swellLen;

        if (dstEnd > 0)
        {
            const int srcOffset = (dstStart < 0) ? (-dstStart) : 0;
            const int clampedDstStart = juce::jmax (0, dstStart);
            const int copyLen = juce::jmin (swellLen - srcOffset, totalSamples - clampedDstStart);

            if (copyLen > 0)
            {
                for (int ch = 0; ch < 2; ++ch)
                    timelineOut.addFrom (ch, clampedDstStart, singleSwell, ch, srcOffset, copyLen);

                // If clipped at sample 0, apply 5 ms micro fade-in at timeline start to avoid click.
                if (srcOffset > 0 && clampedDstStart == 0)
                {
                    const int fadeN = juce::jmin (copyLen, juce::jmax (1, static_cast<int> (std::llround (sampleRate * (kMicroFadeMs / 1000.0)))));
                    for (int i = 0; i < fadeN; ++i)
                    {
                        const float fg = static_cast<float> (i) / static_cast<float> (fadeN);
                        timelineOut.setSample (0, i, timelineOut.getSample (0, i) * fg);
                        timelineOut.setSample (1, i, timelineOut.getSample (1, i) * fg);
                    }
                }
            }
        }

        ++renderedBlocks;
    }

    if (renderedBlocks == 0)
    {
        result.errorMessage = lastBlockErr.isNotEmpty()
                                  ? lastBlockErr
                                  : "SELECTED BLOCKS WERE SILENT. DRAW OVER VOCAL AUDIO.";
        return result;
    }

    // Safety ceiling if overlapping swells ever sum above -1.0 dBTP.
    const float outPeak = timelineOut.getMagnitude (0, totalSamples);
    const float maxAllowed = kNormalizeCeiling * juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 0.0f, params.outputDb));
    if (outPeak > maxAllowed && outPeak > 1.0e-6f)
        timelineOut.applyGain (maxAllowed / outPeak);

    result.peaks = computePeaks (timelineOut);

    const auto now = juce::Time::getCurrentTime();
    const auto stamp = now.formatted ("%Y%m%d_%H%M%S_") + juce::String (now.getMilliseconds()).paddedLeft ('0', 3);
    const auto bounceDir = bounceDirOverride.getFullPathName().isNotEmpty()
                               ? bounceDirOverride
                               : getDefaultBouncesDir();
    const auto wavFile = bounceDir.getChildFile ("PreVerb_" + stamp + ".wav");

    juce::String writeError;
    if (! writeWavFile (timelineOut, sampleRate, wavFile, writeError))
    {
        result.errorMessage = writeError;
        return result;
    }

    if (bounceDirOverride.getFullPathName().isEmpty())
        pruneOldBounces (bounceDir, kDefaultMaxBounceFiles);

    result.buffer = std::move (timelineOut);
    result.exportedFile = wavFile;
    result.success = true;
    return result;
}

void SwellRenderer::publishRawSource (const juce::AudioBuffer<float>& newSource)
{
    auto computedRawPeaks = computePeaks (newSource);

    const int curRawActive = activeRawSlot.load (std::memory_order_relaxed);
    writeRawSlotCursor = (writeRawSlotCursor + 1) % kNumSlots;
    if (writeRawSlotCursor == curRawActive)
        writeRawSlotCursor = (writeRawSlotCursor + 1) % kNumSlots;
    rawSlots[static_cast<size_t> (writeRawSlotCursor)].makeCopyOf (newSource);
    activeRawSlot.store (writeRawSlotCursor, std::memory_order_release);
    activeRawGen.fetch_add (1, std::memory_order_release);

    {
        const juce::ScopedLock sl (metaLock);
        rawPeaks = computedRawPeaks;
    }

    {
        const juce::ScopedLock sl (inputLock);
        cachedDrySlice.makeCopyOf (newSource);
    }

    cachedDryNumSamples.store (newSource.getNumSamples(), std::memory_order_release);
    hasDrySlice.store (true, std::memory_order_release);
}

void SwellRenderer::setDrySliceAndRender (const juce::AudioBuffer<float>& newDrySlice,
                                          const RenderParams& params)
{
    publishRawSource (newDrySlice);
    {
        const juce::ScopedLock sl (inputLock);
        pendingParams = params;
    }
    setState (PluginState::Processing);
    requestedGen.fetch_add (1, std::memory_order_acq_rel);
    notify();
}

void SwellRenderer::setSourceAudioOnly (const juce::AudioBuffer<float>& newSource)
{
    publishRawSource (newSource);
    clearRenderedSwell();
    setState (PluginState::Idle);
}

void SwellRenderer::clearRenderedSwell()
{
    activeSlot.store (-1, std::memory_order_release);
    activeRenderGen.fetch_add (1, std::memory_order_release);
    {
        const juce::ScopedLock sl (metaLock);
        waveformPeaks.fill (0.0f);
        lastExportedFile = juce::File();
        lastErrorMessage.clear();
    }
}

void SwellRenderer::requestReRender (const RenderParams& params)
{
    if (! hasDrySlice.load (std::memory_order_acquire))
        return;

    {
        const juce::ScopedLock sl (inputLock);
        pendingParams = params;
    }
    setState (PluginState::Processing);
    requestedGen.fetch_add (1, std::memory_order_acq_rel);
    notify();
}

bool SwellRenderer::hasCachedDrySlice() const noexcept
{
    return hasDrySlice.load (std::memory_order_acquire);
}

void SwellRenderer::clearError()
{
    const juce::ScopedLock sl (metaLock);
    lastErrorMessage.clear();
}

juce::String SwellRenderer::getErrorMessage() const
{
    const juce::ScopedLock sl (metaLock);
    return lastErrorMessage;
}

void SwellRenderer::setErrorState (const juce::String& message)
{
    {
        const juce::ScopedLock sl (metaLock);
        lastErrorMessage = message;
    }
    setState (PluginState::Error);
}

std::array<float, SwellRenderer::kNumWaveformPeaks> SwellRenderer::getWaveformPeaks() const
{
    const juce::ScopedLock sl (metaLock);
    return waveformPeaks;
}

std::array<float, SwellRenderer::kNumWaveformPeaks> SwellRenderer::getRawWaveformPeaks() const
{
    const juce::ScopedLock sl (metaLock);
    return rawPeaks;
}

juce::File SwellRenderer::getLastExportedFile() const
{
    const juce::ScopedLock sl (metaLock);
    return lastExportedFile;
}

const juce::AudioBuffer<float>* SwellRenderer::getActiveRenderBufferForAudio() const noexcept
{
    const int slot = activeSlot.load (std::memory_order_acquire);
    if (slot < 0 || slot >= kNumSlots)
        return nullptr;
    return &renderSlots[static_cast<size_t> (slot)];
}

const juce::AudioBuffer<float>* SwellRenderer::getActiveRawBufferForAudio() const noexcept
{
    const int slot = activeRawSlot.load (std::memory_order_acquire);
    if (slot < 0 || slot >= kNumSlots)
        return nullptr;
    return &rawSlots[static_cast<size_t> (slot)];
}

void SwellRenderer::run()
{
    int lastProcessedGen = 0;

    while (! threadShouldExit())
    {
        const int targetGen = requestedGen.load (std::memory_order_acquire);
        if (targetGen == lastProcessedGen)
        {
            wait (200);
            continue;
        }

        lastProcessedGen = targetGen;

        juce::AudioBuffer<float> dryCopy;
        RenderParams paramsCopy;
        {
            const juce::ScopedLock sl (inputLock);
            if (cachedDrySlice.getNumSamples() <= 0)
                continue;
            dryCopy.makeCopyOf (cachedDrySlice);
            paramsCopy = pendingParams;
        }

        RenderResult res;
        if (paramsCopy.timelineMode)
            res = renderTimeline (dryCopy, paramsCopy);
        else
            res = renderSwell (dryCopy, paramsCopy);

        if (threadShouldExit())
            break;

        if (requestedGen.load (std::memory_order_acquire) != targetGen)
            continue;

        if (res.success)
        {
            const int currentActive = activeSlot.load (std::memory_order_relaxed);
            writeSlotCursor = (writeSlotCursor + 1) % kNumSlots;
            if (writeSlotCursor == currentActive)
                writeSlotCursor = (writeSlotCursor + 1) % kNumSlots;

            renderSlots[static_cast<size_t> (writeSlotCursor)] = std::move (res.buffer);
            activeSlot.store (writeSlotCursor, std::memory_order_release);
            activeRenderGen.fetch_add (1, std::memory_order_release);

            {
                const juce::ScopedLock sl (metaLock);
                waveformPeaks = res.peaks;
                lastExportedFile = res.exportedFile;
                lastErrorMessage.clear();
            }

            setState (PluginState::Ready);
        }
        else
        {
            setErrorState (res.errorMessage);
        }
    }
}
