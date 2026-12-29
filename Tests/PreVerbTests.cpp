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

    // Test 6: Waveform peaks resolution = 4096 and normalized in [0, 1]
    {
        auto peaks = SwellRenderer::computePeaks (dryBurst);
        bool allValid = (peaks.size() == 4096);
        for (float v : peaks)
        {
            if (! std::isfinite (v) || v < 0.0f || v > 1.0f)
            {
                allValid = false;
                break;
            }
        }
        check (allValid, "Waveform peaks array has 4096 valid normalized bins");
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

    // Test 8: Slow BPM (74 BPM, 1 Bar = 3.24 s) early (CURVE 0%) vs late (CURVE 100%) swell
    {
        RenderParams pEarly;
        pEarly.sizePct = 85.0f;
        pEarly.hpfHz = 180.0f;
        pEarly.lpfHz = 12000.0f;
        pEarly.curve = 0.0f;
        pEarly.lengthIndex = 3; // 1 Bar
        pEarly.bpm = 74.0;
        pEarly.sampleRate = sampleRate;

        RenderParams pLate = pEarly;
        pLate.curve = 1.0f;

        auto resEarly = SwellRenderer::renderSwell (dryBurst, pEarly, tempDir);
        auto resLate = SwellRenderer::renderSwell (dryBurst, pLate, tempDir);

        check (resEarly.success && resLate.success, "74 BPM 1 Bar early & late renders succeed");
        if (resEarly.success && resLate.success)
        {
            const int n = resEarly.buffer.getNumSamples();
            const int half = n / 2;
            const int quarter = n / 4;

            const float earlyFirstHalf = computeRms (resEarly.buffer, 0, half);
            const float lateFirstHalf = computeRms (resLate.buffer, 0, half);
            const float earlyFirstQ = computeRms (resEarly.buffer, 0, quarter);
            const float earlyLastQ = computeRms (resEarly.buffer, n - quarter, quarter);
            const float lateFirstQ = computeRms (resLate.buffer, 0, quarter);
            const float lateLastQ = computeRms (resLate.buffer, n - quarter, quarter);

            check (earlyFirstHalf > 0.08f,
                   "CURVE 0% fills first half of 74 BPM 1 Bar",
                   "earlyFirstHalf=" + juce::String (earlyFirstHalf));
            check (earlyFirstHalf > lateFirstHalf * 2.0f,
                   "CURVE 0% is >2x louder in first half than CURVE 100%",
                   "early=" + juce::String (earlyFirstHalf) + " late=" + juce::String (lateFirstHalf));
            check (earlyLastQ > earlyFirstQ && lateLastQ > lateFirstQ,
                   "Both CURVE 0% and 100% build toward end");
        }
    }

    // Test 9: OUT volume knob scales rendered peak accurately (-6 dB vs 0 dB)
    {
        RenderParams p0;
        p0.sampleRate = sampleRate;
        p0.bpm = 128.0;
        p0.lengthIndex = 2;
        p0.outputDb = 0.0f;

        RenderParams pMinus6 = p0;
        pMinus6.outputDb = -6.0f;

        auto res0 = SwellRenderer::renderSwell (dryBurst, p0, tempDir);
        auto res6 = SwellRenderer::renderSwell (dryBurst, pMinus6, tempDir);
        check (res0.success && res6.success, "OUT 0 dB and -6 dB renders succeed");
        if (res0.success && res6.success)
        {
            const float peak0 = res0.buffer.getMagnitude (0, res0.buffer.getNumSamples());
            const float peak6 = res6.buffer.getMagnitude (0, res6.buffer.getNumSamples());
            check (peak0 <= 0.892f && peak6 <= 0.450f,
                   "OUT -6 dB peak stays <= 0.450 and 0 dB <= -1.0 dBTP",
                   "peak0=" + juce::String (peak0) + " peak6=" + juce::String (peak6));
            const float ratio = peak6 / juce::jmax (1.0e-6f, peak0);
            check (ratio > 0.48f && ratio < 0.52f,
                   "OUT -6 dB is ~0.5x of OUT 0 dB peak",
                   "ratio=" + juce::String (ratio));
        }
    }

    // Test 10: Auto-cleanup old bounces keeps newest 30 files
    {
        auto pruneDir = tempDir.getChildFile ("PruneTest");
        pruneDir.createDirectory();
        for (int i = 0; i < 35; ++i)
        {
            auto f = pruneDir.getChildFile ("PreVerb_20261228_1200" + juce::String (i).paddedLeft ('0', 2) + "_000.wav");
            f.replaceWithText ("dummy");
        }
        SwellRenderer::pruneOldBounces (pruneDir, 30);
        auto remaining = pruneDir.findChildFiles (juce::File::findFiles, false, "PreVerb_*.wav");
        check (remaining.size() == 30,
               "pruneOldBounces keeps exactly 30 newest WAV files",
               "remaining=" + juce::String (remaining.size()));
    }

    // Test 11: Multi-block timeline render (6s vocal track, 2 blocks at 2.0s and 4.5s)
    {
        const int totalSamples = static_cast<int> (sampleRate * 6.0);
        juce::AudioBuffer<float> track (2, totalSamples);
        track.clear();

        const auto b1 = makeSyntheticVocalBurst (sampleRate, 400);
        const int pos1 = static_cast<int> (sampleRate * 2.0);
        const int pos2 = static_cast<int> (sampleRate * 4.5);
        track.copyFrom (0, pos1, b1, 0, 0, b1.getNumSamples());
        track.copyFrom (1, pos1, b1, 1, 0, b1.getNumSamples());
        track.copyFrom (0, pos2, b1, 0, 0, b1.getNumSamples());
        track.copyFrom (1, pos2, b1, 1, 0, b1.getNumSamples());

        RenderParams tp;
        tp.sampleRate = sampleRate;
        tp.bpm = 120.0;
        tp.lengthIndex = 2; // 2 Beats = 1.0s at 120 BPM
        tp.outputDb = 0.0f;
        tp.timelineMode = true;
        tp.blocks = {
            { static_cast<float> (pos1) / static_cast<float> (totalSamples),
              static_cast<float> (pos1 + b1.getNumSamples()) / static_cast<float> (totalSamples) },
            { static_cast<float> (pos2) / static_cast<float> (totalSamples),
              static_cast<float> (pos2 + b1.getNumSamples()) / static_cast<float> (totalSamples) }
        };

        auto res = SwellRenderer::renderTimeline (track, tp, tempDir);
        check (res.success, "Multi-block timeline render succeeds", res.errorMessage);
        if (res.success)
        {
            check (res.buffer.getNumSamples() == totalSamples,
                   "Timeline output is 1:1 sample-aligned with source track",
                   "got=" + juce::String (res.buffer.getNumSamples()) + " expected=" + juce::String (totalSamples));

            const float peak = res.buffer.getMagnitude (0, totalSamples);
            check (peak <= 0.892f && peak > 0.05f,
                   "Timeline peak stays <= -1.0 dBTP",
                   "peak=" + juce::String (peak));

            // Swell 1 should have strong energy just before 2.0s (1.5s..2.0s) and silence at 0.0s..0.5s
            const float rmsLead1 = computeRms (res.buffer, static_cast<int> (sampleRate * 1.5), static_cast<int> (sampleRate * 0.5));
            const float rmsEarlySilence = computeRms (res.buffer, 0, static_cast<int> (sampleRate * 0.5));
            const float rmsLead2 = computeRms (res.buffer, static_cast<int> (sampleRate * 4.0), static_cast<int> (sampleRate * 0.5));

            check (rmsLead1 > 0.05f && rmsLead1 > rmsEarlySilence * 5.0f,
                   "Block 1 swell builds right before 2.0s onset",
                   "lead1=" + juce::String (rmsLead1) + " silence=" + juce::String (rmsEarlySilence));
            check (rmsLead2 > 0.05f,
                   "Block 2 swell builds right before 4.5s onset",
                   "lead2=" + juce::String (rmsLead2));
        }
    }

    // Test 12: Empty blocks in timeline mode returns actionable error
    {
        RenderParams tp;
        tp.sampleRate = sampleRate;
        tp.bpm = 120.0;
        tp.timelineMode = true;
        tp.blocks.clear();

        auto res = SwellRenderer::renderTimeline (dryBurst, tp, tempDir);
        check (! res.success && res.errorMessage.isNotEmpty(),
               "Timeline with 0 blocks returns actionable message",
               res.errorMessage);
    }

    // Test 13: No dead-air gap at the end of rendered swell (before 5 ms micro fade-out)
    {
        RenderParams p;
        p.sampleRate = sampleRate;
        p.bpm = 100.0;
        p.lengthIndex = 3; // 1 Bar
        p.sizePct = 85.0f;
        p.curve = 0.30f;
        p.outputDb = 0.0f;

        auto res = SwellRenderer::renderSwell (dryBurst, p, tempDir);
        check (res.success, "100 BPM 1 Bar render succeeds for gap check", res.errorMessage);
        if (res.success)
        {
            const int n = res.buffer.getNumSamples();
            const int fade5Ms = static_cast<int> (std::llround (sampleRate * 0.005));
            const int win25Ms = static_cast<int> (std::llround (sampleRate * 0.025));
            const int winStart = juce::jmax (0, n - fade5Ms - win25Ms);
            const float overallPeak = res.buffer.getMagnitude (0, n);
            const float tailPeak = res.buffer.getMagnitude (winStart, win25Ms);
            check (tailPeak >= overallPeak * 0.25f,
                   "No dead-air gap before 5 ms micro fade-out",
                   "tailPeak=" + juce::String (tailPeak) + " overallPeak=" + juce::String (overallPeak));
        }
    }

    // Cleanup temp directory
    tempDir.deleteRecursively();

    std::cout << "Total failures: " << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
