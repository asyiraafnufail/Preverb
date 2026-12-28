#pragma once

#include <JuceHeader.h>

namespace PreVerbTheme
{
    // Verified WCAG 2.x tokens from docs/design-preverb.md
    inline const juce::Colour bgBase        { 0xff141416 };
    inline const juce::Colour bgPanel       { 0xff1e1e22 };
    inline const juce::Colour borderSubtle  { 0xff2e2e34 }; // Non-interactive dividers & waveform grid only
    inline const juce::Colour borderControl { 0xff6c6c78 }; // 3.55:1 on bgBase, 3.21:1 on bgPanel (UI boundary)
    inline const juce::Colour textPrimary   { 0xfff0f0f2 }; // 16.17:1 on bgBase, 14.60:1 on bgPanel
    inline const juce::Colour textMuted     { 0xff8a8a94 }; // 5.38:1 on bgBase, 4.86:1 on bgPanel
    inline const juce::Colour accentSignal  { 0xffff5a1f }; // 5.90:1 on bgBase (use bgBase text on fill!)
    inline const juce::Colour stateReady    { 0xffe8e8ec }; // 15.06:1 with bgBase text
    inline const juce::Colour stateDanger   { 0xfff25c5e }; // 5.67:1 on bgBase, 5.12:1 on bgPanel
    inline const juce::Colour buttonHover   { 0xff2a2a30 };
}

class PreVerbLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PreVerbLookAndFeel();

    juce::Font getMediumFont (float height) const;
    juce::Font getSemiBoldFont (float height) const;

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

private:
    juce::Typeface::Ptr interMedium;
    juce::Typeface::Ptr interSemiBold;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreVerbLookAndFeel)
};
