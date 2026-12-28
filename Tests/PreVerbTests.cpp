#include <JuceHeader.h>
#include "SwellRenderer.h"
#include <cmath>
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool condition, const juce::String& name, const juce::String& detail = {})
    {
        if (condition)
        {
            std::cout << "[PASS] " << name << std::endl;
        }
        else
        {
            ++failures;
            std::cerr << "[FAIL] " << name;
            if (detail.isNotEmpty())
                std::cerr << " -> " << detail;
            std::cerr << std::endl;
        }
    }

    juce::AudioBuffer<float> makeSyntheticVocalBurst (double sampleRate, int durationMs)
    {
        const int numSamples = static_cast<int> (std::llround (sampleRate * (durationMs / 1000.0)));
        juce::AudioBuffer<float> buf (2, numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (sampleRate);
            const float env = std::sin (juce::MathConstants<float>::pi * static_cast<float> (i) / static_cast<float> (numSamples));
            const float sig = 0.5f * env * (std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * t)
                                            + 0.4f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * t));
            buf.setSample (0, i, sig);
            buf.setSample (1, i, sig);
        }
        return buf;
    }

    float computeRms (const juce::AudioBuffer<float>& buf, int start, int count)
    {
        double sum = 0.0;
        const int total = count * buf.getNumChannels();
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            for (int i = 0; i < count; ++i)
            {
                const double s = buf.getSample (ch, start + i);
                sum += s * s;
            }
        }
        return static_cast<float> (std::sqrt (sum / juce::jmax (1, total)));
    }
}

int main()
{
    const double sampleRate = 48000.0;
    const auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("PreVerbTests_" + juce::String (juce::Time::currentTimeMillis()));
    tempDir.createDirectory();

    const auto dryBurst = makeSyntheticVocalBurst (sampleRate, 350);

    // Test 1: 128 BPM across all 5 LENGTH choices
    for (int idx = 0; idx < 5; ++idx)
    {
        RenderParams p;
        p.sizePct = 80.0f;
        p.hpfHz = 180.0f;
        p.lpfHz = 12000.0f;
        p.curve = 0.65f;
        p.lengthIndex = idx;
        p.bpm = 128.0;
        p.sampleRate = sampleRate;

        auto res = SwellRenderer::renderSwell (dryBurst, p, tempDir);
        const int expectedSamples = SwellRenderer::computeTargetSamples (idx, 128.0, sampleRate);

        check (res.success, "Render 128 BPM lengthIdx=" + juce::String (idx), res.errorMessage);
        if (res.success)
        {
            check (res.buffer.getNumSamples() == expectedSamples,
                   "Exact BPM-synced sample count idx=" + juce::String (idx),
                   "got=" + juce::String (res.buffer.getNumSamples()) + " expected=" + juce::String (expectedSamples));

            const float peak = res.buffer.getMagnitude (0, res.buffer.getNumSamples());
            check (peak <= 0.892f && peak > 0.01f,
                   "Peak ceiling <= -1.0 dBTP idx=" + juce::String (idx),
                   "peak=" + juce::String (peak));

            const float startAbs = std::abs (res.buffer.getSample (0, 0));
            const float endAbs = std::abs (res.buffer.getSample (0, res.buffer.getNumSamples() - 1));
            check (startAbs < 0.001f && endAbs < 0.001f,
                   "Micro fade-in/out endpoints near zero idx=" + juce::String (idx),
                   "start=" + juce::String (startAbs) + " end=" + juce::String (endAbs));

            const int quarter = res.buffer.getNumSamples() / 4;
            const float rmsFirst = computeRms (res.buffer, 0, quarter);
            const float rmsLast = computeRms (res.buffer, res.buffer.getNumSamples() - quarter, quarter);
            check (rmsLast > rmsFirst,
                   "Swell builds toward end idx=" + juce::String (idx),
                   "rmsFirst=" + juce::String (rmsFirst) + " rmsLast=" + juce::String (rmsLast));

            // Test 3: Exported WAV verification (stereo, 32-bit float, exact length)
            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::AudioFormatReader> reader (wavFormat.createReaderFor (res.exportedFile.createInputStream().release(), true));
            check (reader != nullptr, "Exported WAV readable idx=" + juce::String (idx));
            if (reader != nullptr)
            {
                check (reader->numChannels == 2 && reader->bitsPerSample == 32 && reader->usesFloatingPointData,
                       "WAV is stereo 32-bit float idx=" + juce::String (idx),
                       "ch=" + juce::String (reader->numChannels) + " bits=" + juce::String (reader->bitsPerSample));
                check (reader->lengthInSamples == expectedSamples,
                       "WAV length matches expected idx=" + juce::String (idx));
            }
        }
    }

    // Test 2: Fallback 120 BPM length calculation
    {
        const int expected120 = static_cast<int> (std::llround (2.0 * sampleRate)); // 1 Bar = 4 beats @ 120 BPM = 2.0 s
        const int actual120 = SwellRenderer::computeTargetSamples (3, 0.0, sampleRate);
        check (actual120 == expected120,
               "Fallback 120 BPM sample count for 1 Bar",
               "got=" + juce::String (actual120) + " expected=" + juce::String (expected120));
    }

    // Test 4: Silent input produces actionable ERROR
    {
        juce::AudioBuffer<float> silent (2, static_cast<int> (sampleRate * 0.25));
        silent.clear();

        RenderParams p;
        p.sampleRate = sampleRate;
        p.bpm = 128.0;
        p.lengthIndex = 3;

        auto res = SwellRenderer::renderSwell (silent, p, tempDir);
        check (! res.success && res.errorMessage.isNotEmpty(),
               "Silent input triggers ERROR state with message",
               res.errorMessage);
    }

    // Test 5: Trimmed dry slice render (signal only in second half [0.5, 1.0])
    {
        const int totalSamples = static_cast<int> (sampleRate * 0.6);
        const int half = totalSamples / 2;
        juce::AudioBuffer<float> halfSilent (2, totalSamples);
        halfSilent.clear();
        const auto burst = makeSyntheticVocalBurst (sampleRate, 300);
        const int toCopy = juce::jmin (half, burst.getNumSamples());
        halfSilent.copyFrom (0, half, burst, 0, 0, toCopy);
        halfSilent.copyFrom (1, half, burst, 1, 0, toCopy);

        RenderParams pActive;
        pActive.sampleRate = sampleRate;
        pActive.bpm = 128.0;
        pActive.lengthIndex = 2;
        pActive.trimStart = 0.5f;
        pActive.trimEnd = 1.0f;

        auto resActive = SwellRenderer::renderSwell (halfSilent, pActive, tempDir);
        check (resActive.success, "Trimmed active half [0.5, 1.0] renders cleanly", resActive.errorMessage);
        if (resActive.success)
        {
            const float peak = resActive.buffer.getMagnitude (0, resActive.buffer.getNumSamples());
            check (peak <= 0.892f && peak > 0.01f, "Trimmed render peak ceiling <= -1.0 dBTP", "peak=" + juce::String (peak));
            const int q = resActive.buffer.getNumSamples() / 4;
            check (computeRms (resActive.buffer, resActive.buffer.getNumSamples() - q, q)
                       > computeRms (resActive.buffer, 0, q),
                   "Trimmed render swell builds toward end");
        }

        RenderParams pSilent;
        pSilent.sampleRate = sampleRate;
        pSilent.bpm = 128.0;
        pSilent.lengthIndex = 2;
        pSilent.trimStart = 0.0f;
        pSilent.trimEnd = 0.4f;

        auto resSilent = SwellRenderer::renderSwell (halfSilent, pSilent, tempDir);
        check (! resSilent.success && resSilent.errorMessage.isNotEmpty(),
               "Trimmed silent region [0.0, 0.4] returns actionable ERROR",
               resSilent.errorMessage);
    }

    // Test 6: Waveform peaks resolution = 2048 and normalized in [0, 1]
    {
        auto peaks = SwellRenderer::computePeaks (dryBurst);
        bool allValid = (peaks.size() == 2048);
        for (float v : peaks)
        {
            if (! std::isfinite (v) || v < 0.0f || v > 1.0f)
            {
                allValid = false;
                break;
            }
        }
        check (allValid, "Waveform peaks array has 2048 valid normalized bins");
    }

    // Test 7: Hot 32-bit float vocal burst (+3 dBFS, 1.414f) renders cleanly & normalizes to <= -1.0 dBTP
    {
        auto hotBurst = makeSyntheticVocalBurst (sampleRate, 350);
        const float currentPeak = hotBurst.getMagnitude (0, hotBurst.getNumSamples());
        if (currentPeak > 0.0f)
            hotBurst.applyGain (1.414f / currentPeak);

        RenderParams p;
        p.sampleRate = sampleRate;
        p.bpm = 128.0;
        p.lengthIndex = 3;

        auto res = SwellRenderer::renderSwell (hotBurst, p, tempDir);
        check (res.success, "Hot +3 dBFS 32-bit float input renders cleanly", res.errorMessage);
        if (res.success)
        {
            const float outPeak = res.buffer.getMagnitude (0, res.buffer.getNumSamples());
            check (outPeak <= 0.892f && outPeak > 0.01f,
                   "Hot input output peak-normalized <= -1.0 dBTP",
                   "outPeak=" + juce::String (outPeak));
        }
    }

    // Cleanup temp directory
    tempDir.deleteRecursively();

    std::cout << "Total failures: " << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
