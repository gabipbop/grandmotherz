#include "UI/Panel.h"

namespace gmz::ui
{
namespace
{
namespace colours
{
const juce::Colour panel{0xff0a0a0a};
const juce::Colour panelEdge{0xff050505};
const juce::Colour silk{0xffc9c9c9};  // sérigraphie gris clair
const juce::Colour frame{0xff8c8c8c}; // liseré des modules
const juce::Colour redOn{0xffe0301e};
const juce::Colour redOff{0xff7a1a12};
const juce::Colour wheel{0xfff2f2f2};
} // namespace colours

juce::Font silkFont(float height, bool bold = true)
{
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

struct Module
{
    const char* title;
    float x0, x1, y0, y1; // repère de la photo de référence (panneau de 850 px de large)
};

// Proportions relevées sur la photo de l'édition noire (docs/reference/panel_black.png).
constexpr Module modules[] = {
    {"ARP/SEQ", 118, 188, 85, 322},  {"MODULATION", 191, 318, 85, 322}, {"OSCILLATORS", 322, 450, 85, 322},
    {"MIXER", 453, 520, 85, 322},    {"UTILITIES", 523, 590, 85, 322},  {"FILTER", 594, 720, 85, 322},
    {"ENVELOPE", 724, 850, 85, 322}, {"OUTPUT", 855, 920, 85, 250},     {"SPRING REVERB", 855, 920, 255, 322},
};

constexpr float photoLeft = 110.0f;
constexpr float photoTop = 85.0f;
constexpr float photoScale = 1180.0f / (925.0f - photoLeft);
constexpr float margin = 10.0f;

juce::Rectangle<float> toBase(const Module& m)
{
    return {margin + (m.x0 - photoLeft) * photoScale, margin + (m.y0 - photoTop) * photoScale,
            (m.x1 - m.x0) * photoScale, (m.y1 - m.y0) * photoScale};
}

constexpr float moduleBottom = margin + (322.0f - photoTop) * photoScale;
constexpr float bandHeight = 62.0f;
constexpr float bottomTop = moduleBottom + bandHeight;

void drawFrame(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour(colours::frame);
    g.drawRoundedRectangle(r.reduced(1.5f), 5.0f, 1.2f);
    g.setColour(colours::silk);
    g.setFont(silkFont(11.0f));
    g.drawText(title, r.withHeight(22.0f).withTrimmedTop(5.0f), juce::Justification::centredTop);
}
} // namespace

void Panel::paint(juce::Graphics& g)
{
    const auto scale = static_cast<float>(getWidth()) / static_cast<float>(baseWidth);
    g.addTransform(juce::AffineTransform::scale(scale));

    const juce::Rectangle<float> all{0.0f, 0.0f, static_cast<float>(baseWidth),
                                     static_cast<float>(baseHeight)};
    g.setGradientFill(juce::ColourGradient(colours::panel.brighter(0.015f), 0.0f, 0.0f, colours::panel, 0.0f,
                                           all.getHeight(), false));
    g.fillAll();
    g.setColour(colours::panelEdge);
    g.drawRect(all, 3.0f);

    paintModules(g);
    paintNameBand(g);
    paintLeftHand(g);
    paintRearRow(g);
}

void Panel::paintModules(juce::Graphics& g) const
{
    for (const auto& m : modules)
        drawFrame(g, toBase(m), m.title);
}

void Panel::paintNameBand(juce::Graphics& g) const
{
    const juce::Rectangle<float> band{margin, moduleBottom + 4.0f, baseWidth - 2.0f * margin,
                                      bandHeight - 8.0f};
    g.setColour(colours::frame);
    g.drawRoundedRectangle(band, 4.0f, 1.2f);

    // « GRAND » plein, « MOTHERZ » en clair : même traitement que le bandeau d'origine, sans logo.
    auto text = band.reduced(14.0f, 6.0f);
    const auto big = silkFont(40.0f);
    juce::GlyphArrangement ga;
    ga.addLineOfText(big, "GRAND", text.getX(), text.getBottom() - 8.0f);
    juce::Path full;
    ga.createPath(full);
    g.setColour(colours::silk);
    g.fillPath(full);

    const auto grandWidth = full.getBounds().getWidth();
    juce::GlyphArrangement ga2;
    ga2.addLineOfText(big, "MOTHERZ", text.getX() + grandWidth + 4.0f, text.getBottom() - 8.0f);
    juce::Path outline;
    ga2.createPath(outline);
    g.strokePath(outline, juce::PathStrokeType(1.3f));

    const auto subX = text.getX() + grandWidth + 4.0f + outline.getBounds().getWidth() + 14.0f;
    g.setFont(silkFont(15.0f));
    g.drawText("SEMI-MODULAR", juce::Rectangle<float>{subX, text.getY() + 6.0f, 300.0f, 18.0f},
               juce::Justification::centredLeft);
    g.drawText("ANALOG SYNTHESIZER", juce::Rectangle<float>{subX, text.getY() + 24.0f, 300.0f, 18.0f},
               juce::Justification::centredLeft);
}

void Panel::paintLeftHand(juce::Graphics& g) const
{
    const juce::Rectangle<float> area{margin, bottomTop + 4.0f, 300.0f, baseHeight - bottomTop - 14.0f};
    g.setColour(colours::frame);
    g.drawRoundedRectangle(area, 5.0f, 1.2f);

    // GLIDE
    const juce::Rectangle<float> glide{area.getX() + 18.0f, area.getY() + 16.0f, 34.0f, 34.0f};
    g.setColour(juce::Colours::black);
    g.fillEllipse(glide);
    g.setColour(colours::silk);
    g.drawEllipse(glide, 1.0f);
    g.setFont(silkFont(9.0f));
    g.drawText("GLIDE", glide.translated(0.0f, 36.0f).withHeight(12.0f), juce::Justification::centred);

    // PLAY / HOLD / TAP : boutons carrés rouges
    const char* labels[] = {"PLAY", "HOLD", "TAP"};
    const char* alt[] = {"(TIE)", "(REST)", "(ACCENT)"};
    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> b{area.getX() + 70.0f + static_cast<float>(i) * 40.0f,
                                       area.getY() + 20.0f, 32.0f, 26.0f};
        g.setColour(i == 0 ? colours::redOn : colours::redOff);
        g.fillRoundedRectangle(b, 2.0f);
        g.setColour(colours::silk);
        g.drawText(labels[i], b.translated(0.0f, 28.0f).withHeight(11.0f), juce::Justification::centred);
        g.setFont(silkFont(7.5f, false));
        g.drawText(alt[i], b.translated(0.0f, 39.0f).withHeight(10.0f), juce::Justification::centred);
        g.setFont(silkFont(9.0f));
    }

    // Molettes PITCH et MOD : blanches, verticales, crantées.
    const char* wheels[] = {"PITCH", "MOD"};
    for (int i = 0; i < 2; ++i)
    {
        const juce::Rectangle<float> w{area.getX() + 205.0f + static_cast<float>(i) * 44.0f,
                                       area.getY() + 14.0f, 20.0f, area.getHeight() - 42.0f};
        g.setColour(juce::Colours::black);
        g.fillRoundedRectangle(w.expanded(4.0f), 4.0f);
        g.setColour(colours::wheel);
        g.fillRoundedRectangle(w, 3.0f);
        g.setColour(colours::wheel.darker(0.35f));
        for (float y = w.getY() + 4.0f; y < w.getBottom() - 2.0f; y += 5.0f)
            g.drawHorizontalLine(static_cast<int>(y), w.getX() + 2.0f, w.getRight() - 2.0f);
        g.setColour(colours::silk);
        g.drawText(wheels[i], w.withY(w.getBottom() + 6.0f).withHeight(12.0f).expanded(10.0f, 0.0f),
                   juce::Justification::centred);
    }
}

void Panel::paintRearRow(juce::Graphics& g) const
{
    const float x = margin + 310.0f;
    const juce::Rectangle<float> area{x, bottomTop + 4.0f, baseWidth - margin - x,
                                      baseHeight - bottomTop - 14.0f};
    drawFrame(g, area, "REAR PANEL");

    const char* jacks[] = {"FINE TUNE", "CLOCK IN",     "ON / OFF IN", "RESET IN",
                           "CLOCK OUT", "EURORACK OUT", "REVERB OUT",  "INSTRUMENT IN"};
    const bool isOutput[] = {false, false, false, false, true, true, true, false};
    const float step = area.getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i)
    {
        const auto cx = area.getX() + step * (static_cast<float>(i) + 0.5f);
        const auto cy = area.getCentreY() + 4.0f;
        const bool knob = i == 0;
        const float d = knob ? 30.0f : 14.0f;
        const juce::Rectangle<float> j{cx - d / 2.0f, cy - d / 2.0f, d, d};
        g.setColour(juce::Colours::black);
        g.fillEllipse(j);
        g.setColour(colours::silk);
        g.drawEllipse(j, knob ? 1.0f : 2.0f);

        const juce::Rectangle<float> label{cx - step / 2.0f + 4.0f, cy - 34.0f, step - 8.0f, 12.0f};
        if (isOutput[i])
        {
            // Sorties : cartouche inversé, comme sur le panneau d'origine.
            g.fillRoundedRectangle(label, 2.0f);
            g.setColour(colours::panel);
        }
        g.setFont(silkFont(8.5f));
        g.drawText(jacks[i], label, juce::Justification::centred);
    }
}
} // namespace gmz::ui
