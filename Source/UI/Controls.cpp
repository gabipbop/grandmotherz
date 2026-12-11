#include "UI/Controls.h"

namespace gmz::ui
{
namespace
{
const juce::Colour silk{0xffe8e6e0};
const juce::Colour redOn{0xffe0301e};
const juce::Colour redOff{0xff5a1610};

int frameFor(const Strip& s, float proportion)
{
    return juce::roundToInt(juce::jlimit(0.0f, 1.0f, proportion) * static_cast<float>(s.frames - 1));
}

// Repli sans visuels : disque noir et index blanc.
void drawVectorKnob(juce::Graphics& g, juce::Rectangle<float> r, float proportion)
{
    r = r.reduced(r.getWidth() * 0.18f);
    g.setColour(juce::Colour(0xff151515));
    g.fillEllipse(r);
    g.setColour(silk);
    g.drawEllipse(r, 1.0f);
    const float a = juce::degreesToRadians(-150.0f + 300.0f * proportion);
    const auto c = r.getCentre();
    g.drawLine(c.x, c.y, c.x + std::sin(a) * r.getWidth() * 0.45f, c.y - std::cos(a) * r.getWidth() * 0.45f,
               2.0f);
}
} // namespace

// --- Knob
// ----------------------------------------------------------------------------------------------------
Knob::Knob(const Assets& a, const Strip* s, juce::RangedAudioParameter& p, float diameter)
    : juce::Slider(juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), assets(a), strip(s),
      attachment(p, *this)
{
    setSize(juce::roundToInt(diameter), juce::roundToInt(diameter));
    setDoubleClickReturnValue(true, p.convertFrom0to1(p.getDefaultValue()));
    setPopupDisplayEnabled(true, true, nullptr);
    setScrollWheelEnabled(true);
    setMouseDragSensitivity(280);
    setTooltip(p.getName(64));
}

void Knob::setFine(bool fine)
{
    fineLatched = fine;
}

void Knob::mouseDown(const juce::MouseEvent& e)
{
    setMouseDragSensitivity(fineLatched || e.mods.isShiftDown() ? 1400 : 280);
    juce::Slider::mouseDown(e);
}

void Knob::paint(juce::Graphics& g)
{
    const auto t = static_cast<float>(valueToProportionOfLength(getValue()));
    const auto bounds = getLocalBounds().toFloat();
    if (strip != nullptr)
    {
        // Course des visuels (−150°..+150°) = course du paramètre.
        assets.drawFrame(g, *strip, frameFor(*strip, t), bounds.getCentre(), bounds.getWidth());
    }
    else
    {
        drawVectorKnob(g, bounds, t);
    }
}

bool Knob::hitTest(int x, int y)
{
    return getLocalBounds()
        .toFloat()
        .reduced(static_cast<float>(getWidth()) * 0.12f)
        .contains(static_cast<float>(x), static_cast<float>(y));
}

// --- Fader
// ---------------------------------------------------------------------------------------------------
Fader::Fader(const Assets& a, const Strip* s, juce::RangedAudioParameter& p, float t)
    : juce::Slider(juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), assets(a), strip(s), travel(t),
      attachment(p, *this)
{
    setDoubleClickReturnValue(true, p.convertFrom0to1(p.getDefaultValue()));
    setMouseDragSensitivity(juce::roundToInt(travel)); // le capuchon suit la souris
    setPopupDisplayEnabled(true, true, nullptr);
    setTooltip(p.getName(64));
}

void Fader::paint(juce::Graphics& g)
{
    const auto t = static_cast<float>(valueToProportionOfLength(getValue()));
    const auto cap = strip != nullptr ? static_cast<float>(strip->frame1x) : 30.0f;
    const juce::Point<float> centre{static_cast<float>(getWidth()) * 0.5f, cap * 0.5f + (1.0f - t) * travel};
    if (strip != nullptr)
    {
        assets.drawFrame(g, *strip, 0, centre, cap);
    }
    else
    {
        g.setColour(juce::Colour(0xff151515));
        g.fillRoundedRectangle(juce::Rectangle<float>{cap * 0.6f, cap * 0.35f}.withCentre(centre), 2.0f);
        g.setColour(silk);
        g.drawHorizontalLine(juce::roundToInt(centre.y), centre.x - cap * 0.3f, centre.x + cap * 0.3f);
    }
}

// --- Selector
// ------------------------------------------------------------------------------------------------
Selector::Selector(const Assets& a, const Strip* s, juce::RangedAudioParameter& p,
                   juce::Array<float> positionsDeg)
    : assets(a), strip(s), param(p), degrees(std::move(positionsDeg)),
      attachment(p, [this](float) { repaint(); })
{
    const int n = p.getNumSteps();
    if (degrees.size() != n)
    {
        degrees.clear();
        for (int i = 0; i < n; ++i)
            degrees.add(-50.0f + 100.0f * static_cast<float>(i) / static_cast<float>(std::max(1, n - 1)));
    }
    setTooltip(p.getName(64));
    attachment.sendInitialUpdate();
}

int Selector::index() const
{
    return juce::roundToInt(param.convertFrom0to1(param.getValue()));
}

void Selector::step(int delta)
{
    const int target = juce::jlimit(0, degrees.size() - 1, index() + delta);
    attachment.setValueAsCompleteGesture(static_cast<float>(target));
}

void Selector::paint(juce::Graphics& g)
{
    const float deg = degrees[juce::jlimit(0, degrees.size() - 1, index())];
    const auto bounds = getLocalBounds().toFloat();
    if (strip != nullptr)
    {
        const float t = (deg - strip->sweepLo) / (strip->sweepHi - strip->sweepLo);
        assets.drawFrame(g, *strip, frameFor(*strip, t), bounds.getCentre(), bounds.getWidth());
    }
    else
    {
        drawVectorKnob(g, bounds, (deg + 150.0f) / 300.0f);
    }
}

void Selector::mouseDown(const juce::MouseEvent&)
{
    dragStartIndex = index();
    dragged = false;
}

void Selector::mouseDrag(const juce::MouseEvent& e)
{
    // Un cran tous les 18 px (vers le haut ou vers la droite = cran suivant).
    const int delta = (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 18;
    if (delta != 0 || dragged)
    {
        dragged = true;
        const int target = juce::jlimit(0, degrees.size() - 1, dragStartIndex + delta);
        if (target != index())
            attachment.setValueAsCompleteGesture(static_cast<float>(target));
    }
}

void Selector::mouseUp(const juce::MouseEvent& e)
{
    if (!dragged)
        step(e.position.x < static_cast<float>(getWidth()) * 0.5f ? -1 : 1);
}

void Selector::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    step(w.deltaY > 0.0f ? 1 : -1);
}

// --- Toggle
// --------------------------------------------------------------------------------------------------
Toggle::Toggle(const Assets& a, const Strip* s, juce::RangedAudioParameter& p, std::array<int, 3> map)
    : assets(a), strip(s), param(p), toParam(map), attachment(p, [this](float) { repaint(); })
{
    setTooltip(p.getName(64));
    attachment.sendInitialUpdate();
}

int Toggle::position() const
{
    const int choice = juce::roundToInt(param.convertFrom0to1(param.getValue()));
    for (int i = 0; i < 3; ++i)
        if (toParam[static_cast<std::size_t>(i)] == choice)
            return i;
    return 0;
}

void Toggle::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const int pos = position();
    if (strip != nullptr)
    {
        assets.drawFrame(g, *strip, pos, bounds.getCentre(), bounds.getWidth());
        return;
    }
    const auto c = bounds.getCentre();
    g.setColour(silk);
    g.fillEllipse(juce::Rectangle<float>{8.0f, 8.0f}.withCentre(c));
    const float a = juce::degreesToRadians(-35.0f + 35.0f * static_cast<float>(pos));
    g.drawLine(c.x, c.y, c.x + std::sin(a) * 12.0f, c.y - std::cos(a) * 12.0f, 3.0f);
}

void Toggle::mouseDown(const juce::MouseEvent& e)
{
    // Clic à gauche / à droite du levier : il bascule d'une position de ce côté.
    const int pos =
        juce::jlimit(0, 2, position() + (e.position.x < static_cast<float>(getWidth()) * 0.5f ? -1 : 1));
    attachment.setValueAsCompleteGesture(static_cast<float>(toParam[static_cast<std::size_t>(pos)]));
}

// --- PanelButton
// ---------------------------------------------------------------------------------------------
PanelButton::PanelButton(const Assets& a, const Strip* s, float d) : assets(a), strip(s), diameter(d)
{
    setSize(juce::roundToInt(d), juce::roundToInt(d));
}

void PanelButton::refresh()
{
    if ((isLit != nullptr && isLit()) != shownLit)
        repaint();
}

void PanelButton::paint(juce::Graphics& g)
{
    const bool lit = isLit != nullptr && isLit();
    shownLit = lit;
    const auto bounds = getLocalBounds().toFloat();
    if (strip != nullptr)
    {
        assets.drawFrame(g, *strip, lit ? 1 : 0, bounds.getCentre(), diameter);
        return;
    }
    const auto r = bounds.reduced(diameter * 0.22f);
    g.setColour(lit ? redOn : redOff);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
}

void PanelButton::mouseDown(const juce::MouseEvent&)
{
    if (onPress)
        onPress();
    repaint();
}

void PanelButton::mouseUp(const juce::MouseEvent&)
{
    if (onRelease)
        onRelease();
    repaint();
}

bool PanelButton::hitTest(int x, int y)
{
    return getLocalBounds()
        .toFloat()
        .reduced(diameter * 0.2f)
        .contains(static_cast<float>(x), static_cast<float>(y));
}

// --- Led
// -----------------------------------------------------------------------------------------------------
Led::Led(const Assets& a, const Strip* s) : assets(a), strip(s)
{
    setInterceptsMouseClicks(false, false);
}

void Led::setOn(bool on)
{
    if (on != lit)
    {
        lit = on;
        repaint();
    }
}

void Led::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (strip != nullptr)
    {
        assets.drawFrame(g, *strip, lit ? 1 : 0, bounds.getCentre(), bounds.getWidth());
        return;
    }
    g.setColour(lit ? redOn : redOff);
    g.fillEllipse(bounds.reduced(2.0f));
}

// --- Wheel
// ---------------------------------------------------------------------------------------------------
Wheel::Wheel(juce::RangedAudioParameter& p, bool spring)
    : param(p), springBack(spring), attachment(p, [this](float v) { showValue(v); })
{
    setTooltip(p.getName(64));
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    attachment.sendInitialUpdate();
}

void Wheel::showValue(float value)
{
    if (!juce::approximatelyEqual(value, shown))
    {
        shown = value;
        repaint();
    }
}

void Wheel::paint(juce::Graphics& g)
{
    const auto slot = getLocalBounds().toFloat();
    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(slot, 4.0f);

    // Molette blanche crantée : les stries défilent avec la valeur, ombrées vers les bords (cylindre).
    const auto w = slot.reduced(4.0f);
    const float range = param.getNormalisableRange().end - param.getNormalisableRange().start;
    const float t = (shown - param.getNormalisableRange().start) / range; // 0..1
    juce::ColourGradient shade(juce::Colour(0xff8f8f8f), w.getX(), w.getY(), juce::Colour(0xff8f8f8f),
                               w.getX(), w.getBottom(), false);
    shade.addColour(0.5, juce::Colour(0xfff4f4f2));
    g.setGradientFill(shade);
    g.fillRoundedRectangle(w, 3.0f);
    const float pitch = 6.0f;
    const float offset = std::fmod((1.0f - t) * w.getHeight() * 0.9f, pitch);
    for (float y = w.getY() + offset; y < w.getBottom(); y += pitch)
    {
        const float k = std::abs((y - w.getCentreY()) / (w.getHeight() * 0.5f)); // 0 au milieu, 1 aux bords
        g.setColour(juce::Colour(0xff000000).withAlpha(0.18f + 0.25f * k));
        g.fillRect(w.getX() + 1.0f, y, w.getWidth() - 2.0f, 1.2f * (1.0f - 0.6f * k));
    }
    // Repère de position (centre pour PITCH, bas pour MOD).
    const float markY = w.getY() + (1.0f - t) * w.getHeight();
    g.setColour(juce::Colour(0xff202020));
    g.fillRect(w.getX(), juce::jlimit(w.getY(), w.getBottom() - 2.0f, markY - 1.0f), w.getWidth(), 2.0f);
}

void Wheel::mouseDown(const juce::MouseEvent&)
{
    attachment.beginGesture();
    dragStart = param.convertFrom0to1(param.getValue());
}

void Wheel::mouseDrag(const juce::MouseEvent& e)
{
    const auto r = param.getNormalisableRange();
    const float perPixel = (r.end - r.start) / (static_cast<float>(getHeight()) * 0.9f);
    const float v = juce::jlimit(r.start, r.end,
                                 dragStart - static_cast<float>(e.getDistanceFromDragStartY()) * perPixel);
    attachment.setValueAsPartOfGesture(v);
}

void Wheel::mouseUp(const juce::MouseEvent&)
{
    if (springBack)
        attachment.setValueAsPartOfGesture(0.0f); // la molette PITCH revient au centre
    attachment.endGesture();
}
} // namespace gmz::ui
