#include "UI/Cables.h"

#include "PluginProcessor.h"

namespace gmz::ui
{
namespace
{
constexpr float jackRadius = 9.0f;

// Couleurs de câbles de patch, attribuées dans l'ordre.
const juce::Colour palette[] = {juce::Colour(0xffd8342a), juce::Colour(0xffe8b923), juce::Colour(0xff2f7fd0),
                                juce::Colour(0xff3aa055), juce::Colour(0xffe2742b), juce::Colour(0xff8a55c8),
                                juce::Colour(0xffe9e6dd), juce::Colour(0xff2b2b2b)};

bool isSource(Jack j)
{
    return j.kind != Jack::Kind::input;
}

bool isTarget(Jack j)
{
    return j.kind != Jack::Kind::output;
}
} // namespace

CableLayer::CableLayer(GrandmotherzProcessor& p) : processor(p)
{
    startTimerHz(20);
}

CableLayer::~CableLayer()
{
    stopTimer();
}

void CableLayer::addJack(Jack jack, juce::Point<float> centre)
{
    spots.push_back({jack, centre});
    rebuild();
}

std::optional<juce::Point<float>> CableLayer::jackCentre(Jack jack) const
{
    for (const auto& s : spots)
        if (s.jack == jack)
            return s.centre;
    return std::nullopt;
}

void CableLayer::timerCallback()
{
    const auto bay = processor.getPatch();
    if (!(bay == shown))
    {
        shown = bay;
        rebuild();
    }
}

int CableLayer::spotFor(Jack j, std::vector<int>& multUse) const
{
    // MULT : chaque câble prend le jack physique libre suivant de son bloc.
    if (j.kind == Jack::Kind::mult)
    {
        auto& used = multUse[j.index];
        int seen = 0;
        for (std::size_t i = 0; i < spots.size(); ++i)
            if (spots[i].jack == j && seen++ == used)
            {
                ++used;
                return static_cast<int>(i);
            }
        return -1;
    }
    for (std::size_t i = 0; i < spots.size(); ++i)
        if (spots[i].jack == j)
            return static_cast<int>(i);
    return -1;
}

void CableLayer::rebuild()
{
    // Couleur gardée pour un câble qui existe déjà (même bouts) ; nouvelle couleur sinon.
    const auto previous = cables;
    cables.clear();
    std::vector<int> multUse(numMults, 0);
    auto add = [&](Jack from, Jack to)
    {
        Cable c{from, to, spotFor(from, multUse), spotFor(to, multUse), {}};
        auto same = std::find_if(previous.begin(), previous.end(),
                                 [&](const Cable& o) { return o.from == from && o.to == to; });
        c.colour = same != previous.end()
                       ? same->colour
                       : palette[static_cast<std::size_t>(nextColour++) % std::size(palette)];
        if (c.fromSpot >= 0 && c.toSpot >= 0)
            cables.push_back(c);
    };
    for (int m = 0; m < numMults; ++m)
        for (int o = 0; o < numOutputs; ++o)
            if ((shown.multInputs(m) >> o) & 1u)
                add(Jack::of(static_cast<Out>(o)), Jack::mult(m));
    for (int i = 0; i < numInputs; ++i)
    {
        const auto src = shown.source(static_cast<In>(i));
        if (src == PatchBay::none)
            continue;
        const auto from = src >= PatchBay::firstMult ? Jack::mult(src - PatchBay::firstMult)
                                                     : Jack::of(static_cast<Out>(src));
        add(from, Jack::of(static_cast<In>(i)));
    }
    repaint();
}

juce::Path CableLayer::cablePath(juce::Point<float> a, juce::Point<float> b)
{
    // Chaînette approchée : deux points de contrôle tirés vers le bas, d'autant plus que le câble est long.
    const float dist = a.getDistanceFrom(b);
    const float sag = 25.0f + dist * 0.38f;
    juce::Path p;
    p.startNewSubPath(a);
    p.cubicTo(a + juce::Point<float>{(b.x - a.x) * 0.2f, sag},
              b + juce::Point<float>{(a.x - b.x) * 0.2f, sag}, b);
    return p;
}

void CableLayer::drawCable(juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour colour,
                           bool plugB)
{
    const auto path = cablePath(a, b);
    const juce::PathStrokeType round(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Ombre portée sur le panneau.
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.strokePath(path,
                 juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 juce::AffineTransform::translation(4.0f, 7.0f));
    // Gaine : bord sombre, corps, reflet.
    g.setColour(colour.darker(0.9f));
    g.strokePath(path,
                 juce::PathStrokeType(7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(colour);
    g.strokePath(path, round);
    g.setColour(colour.brighter(0.9f).withAlpha(0.55f));
    g.strokePath(path,
                 juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 juce::AffineTransform::translation(-1.0f, -1.6f));

    // Fiches : manchon noir et bague de la couleur du câble.
    auto plug = [&](juce::Point<float> c)
    {
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillEllipse(juce::Rectangle<float>{17.0f, 17.0f}.withCentre(c + juce::Point<float>{2.0f, 3.0f}));
        g.setColour(juce::Colour(0xff121212));
        g.fillEllipse(juce::Rectangle<float>{16.0f, 16.0f}.withCentre(c));
        g.setColour(colour);
        g.drawEllipse(juce::Rectangle<float>{11.0f, 11.0f}.withCentre(c), 2.2f);
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.fillEllipse(juce::Rectangle<float>{4.0f, 3.0f}.withCentre(c + juce::Point<float>{-3.0f, -4.0f}));
    };
    plug(a);
    if (plugB)
        plug(b);
}

void CableLayer::paint(juce::Graphics& g)
{
    for (const auto& c : cables)
        drawCable(g, spots[static_cast<std::size_t>(c.fromSpot)].centre,
                  spots[static_cast<std::size_t>(c.toSpot)].centre, c.colour, true);
    if (anchor >= 0)
        drawCable(g, spots[static_cast<std::size_t>(anchor)].centre, loose, looseColour, true);
}

int CableLayer::spotAt(juce::Point<float> p) const
{
    for (std::size_t i = 0; i < spots.size(); ++i)
        if (spots[i].centre.getDistanceFrom(p) <= jackRadius)
            return static_cast<int>(i);
    return -1;
}

bool CableLayer::hitTest(int x, int y)
{
    return anchor >= 0 || spotAt({static_cast<float>(x), static_cast<float>(y)}) >= 0;
}

void CableLayer::removeAll(int spot)
{
    for (const auto& c : cables)
        if (c.fromSpot == spot || c.toSpot == spot)
            processor.disconnect(c.from, c.to);
}

void CableLayer::mouseDown(const juce::MouseEvent& e)
{
    const int spot = spotAt(e.position);
    if (spot < 0)
        return;
    if (e.mods.isPopupMenu())
    {
        removeAll(spot);
        return;
    }
    loose = e.position;
    // Décrocher : un câble qui arrive sur cette entrée, ou qui occupe ce jack de MULT.
    for (const auto& c : cables)
    {
        const bool atInput =
            c.toSpot == spot && spots[static_cast<std::size_t>(spot)].jack.kind == Jack::Kind::input;
        const bool atMult = (c.fromSpot == spot || c.toSpot == spot) &&
                            spots[static_cast<std::size_t>(spot)].jack.kind == Jack::Kind::mult;
        if (atInput || atMult)
        {
            anchor = c.fromSpot == spot ? c.toSpot : c.fromSpot;
            looseColour = c.colour;
            processor.disconnect(c.from, c.to);
            return;
        }
    }
    anchor = spot;
    looseColour = palette[static_cast<std::size_t>(nextColour) % std::size(palette)];
}

void CableLayer::mouseDrag(const juce::MouseEvent& e)
{
    if (anchor < 0)
        return;
    loose = e.position;
    repaint();
}

void CableLayer::mouseUp(const juce::MouseEvent& e)
{
    if (anchor < 0)
        return;
    const int target = spotAt(e.position);
    if (target >= 0 && target != anchor)
    {
        const auto a = spots[static_cast<std::size_t>(anchor)].jack;
        const auto b = spots[static_cast<std::size_t>(target)].jack;
        // Le câble branché garde la couleur qu'il avait en main (prochaine couleur de la palette).
        if (!(isSource(a) && isTarget(b) && processor.connect(a, b)) && isSource(b) && isTarget(a))
            processor.connect(b, a);
    }
    anchor = -1;
    timerCallback();
    repaint();
}

void CableLayer::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int spot = spotAt(e.position);
    if (spot >= 0)
        removeAll(spot);
}
} // namespace gmz::ui
