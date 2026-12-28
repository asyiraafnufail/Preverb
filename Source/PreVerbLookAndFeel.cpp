#include "PreVerbLookAndFeel.h"
#include "BinaryData.h"

PreVerbLookAndFeel::PreVerbLookAndFeel()
{
    interMedium = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf,
                                                           BinaryData::InterMedium_ttfSize);
    interSemiBold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf,
                                                             BinaryData::InterSemiBold_ttfSize);

    setColour (juce::ResizableWindow::backgroundColourId, PreVerbTheme::bgBase);
    setColour (juce::Label::textColourId, PreVerbTheme::textPrimary);
    setColour (juce::TextButton::buttonColourId, PreVerbTheme::bgPanel);
    setColour (juce::TextButton::buttonOnColourId, PreVerbTheme::accentSignal);
    setColour (juce::TextButton::textColourOffId, PreVerbTheme::textPrimary);
    setColour (juce::TextButton::textColourOnId, PreVerbTheme::bgBase);
    setColour (juce::TooltipWindow::backgroundColourId, PreVerbTheme::bgBase);
    setColour (juce::TooltipWindow::textColourId, PreVerbTheme::textPrimary);
    setColour (juce::TooltipWindow::outlineColourId, PreVerbTheme::borderControl);
}

juce::Font PreVerbLookAndFeel::getMediumFont (float height) const
{
    if (interMedium != nullptr)
        return juce::Font (juce::FontOptions (interMedium).withHeight (height));
    return juce::Font (juce::FontOptions (height));
}

juce::Font PreVerbLookAndFeel::getSemiBoldFont (float height) const
{
    if (interSemiBold != nullptr)
        return juce::Font (juce::FontOptions (interSemiBold).withHeight (height));
    return juce::Font (juce::FontOptions (height, juce::Font::bold));
}

void PreVerbLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                           int x, int y, int width, int height,
                                           float sliderPos,
                                           float rotaryStartAngle,
                                           float rotaryEndAngle,
                                           juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const auto centre = bounds.getCentre();
    const float strokeWidth = 2.5f;
    const float arcRadius = juce::jmax (4.0f, radius - strokeWidth * 0.5f);

    const float toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Background track arc (border.control: 3.55:1 on bgBase).
    juce::Path backgroundArc;
    backgroundArc.addCentredArc (centre.x, centre.y,
                                 arcRadius, arcRadius,
                                 0.0f,
                                 rotaryStartAngle, rotaryEndAngle,
                                 true);

    g.setColour (slider.isEnabled() ? PreVerbTheme::borderControl : PreVerbTheme::borderSubtle);
    g.strokePath (backgroundArc, juce::PathStrokeType (strokeWidth,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

    // Active value arc (accent.signal on hover/drag/focus, text.primary at rest).
    if (slider.isEnabled() && sliderPos > 0.0f)
    {
        const bool isActive = slider.isMouseOverOrDragging() || slider.hasKeyboardFocus (false);
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y,
                                arcRadius, arcRadius,
                                0.0f,
                                rotaryStartAngle, toAngle,
                                true);

        g.setColour (isActive ? PreVerbTheme::accentSignal : PreVerbTheme::textPrimary);
        g.strokePath (valueArc, juce::PathStrokeType (strokeWidth,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // Minimal indicator line from inner edge toward arc position.
    const float angle = toAngle - juce::MathConstants<float>::halfPi;
    const float innerR = arcRadius * 0.48f;
    const float outerR = arcRadius * 0.88f;
    const juce::Point<float> p1 (centre.x + std::cos (angle) * innerR,
                                 centre.y + std::sin (angle) * innerR);
    const juce::Point<float> p2 (centre.x + std::cos (angle) * outerR,
                                 centre.y + std::sin (angle) * outerR);

    g.setColour (slider.isEnabled() ? PreVerbTheme::textPrimary : PreVerbTheme::textMuted);
    g.drawLine (juce::Line<float> (p1, p2), 2.0f);

    // High-contrast 2px keyboard focus ring (R-32).
    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (PreVerbTheme::textPrimary);
        g.drawEllipse (centre.x - radius - 2.0f, centre.y - radius - 2.0f,
                       (radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f,
                       2.0f);
    }
}

void PreVerbLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour& /*backgroundColour*/,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (1.5f);
    const float radius = 3.0f;
    const bool enabled = button.isEnabled();
    const bool toggledOn = button.getToggleState();

    juce::Colour fill = PreVerbTheme::bgPanel;
    juce::Colour border = PreVerbTheme::borderControl;

    if (! enabled)
    {
        fill = PreVerbTheme::bgBase;
        border = PreVerbTheme::borderSubtle;
    }
    else if (toggledOn)
    {
        fill = button.findColour (juce::TextButton::buttonOnColourId);
        border = fill;
        if (shouldDrawButtonAsDown)
            fill = fill.darker (0.12f);
        else if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter (0.08f);
    }
    else
    {
        const auto customOff = button.findColour (juce::TextButton::buttonColourId);
        fill = customOff;
        if (shouldDrawButtonAsDown)
            fill = (customOff == PreVerbTheme::bgPanel) ? PreVerbTheme::borderSubtle : customOff.darker (0.12f);
        else if (shouldDrawButtonAsHighlighted)
            fill = (customOff == PreVerbTheme::bgPanel) ? PreVerbTheme::buttonHover : customOff.brighter (0.06f);

        if (customOff == PreVerbTheme::stateReady)
            border = PreVerbTheme::stateReady;
    }

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

    g.setColour (border);
    g.drawRoundedRectangle (bounds, radius, 1.0f);

    // High-contrast 2px keyboard focus ring offset 1px outside (R-32).
    if (button.hasKeyboardFocus (false))
    {
        g.setColour (PreVerbTheme::textPrimary);
        g.drawRoundedRectangle (bounds.expanded (1.5f), radius + 1.0f, 2.0f);
    }
}

void PreVerbLookAndFeel::drawButtonText (juce::Graphics& g,
                                         juce::TextButton& button,
                                         bool /*shouldDrawButtonAsHighlighted*/,
                                         bool /*shouldDrawButtonAsDown*/)
{
    const bool enabled = button.isEnabled();
    const bool toggledOn = button.getToggleState();

    juce::Colour textCol = PreVerbTheme::textPrimary;
    if (! enabled)
    {
        textCol = PreVerbTheme::textMuted;
    }
    else if (toggledOn)
    {
        textCol = button.findColour (juce::TextButton::textColourOnId);
    }
    else
    {
        textCol = button.findColour (juce::TextButton::textColourOffId);
    }

    auto font = getSemiBoldFont (11.0f).withExtraKerningFactor (0.04f);
    g.setFont (font);
    g.setColour (textCol);
    g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
}
