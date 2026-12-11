#pragma once

#include "Patch/PatchBay.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>

class GrandmotherzProcessor;

// Câbles de patch dessinés en direct au-dessus du panneau : courbe qui pend, ombre portée, reflet, fiches.
// Glisser depuis un jack tire un câble ; le lâcher sur un jack compatible le branche (API de la patch bay du
// processor, côté message thread). Glisser depuis une entrée patchée (ou un jack de MULT occupé) décroche le
// câble ; le lâcher dans le vide le retire. Clic droit ou double-clic sur un jack : retire ses câbles.
namespace gmz::ui
{
class CableLayer final : public juce::Component, private juce::Timer
{
public:
    explicit CableLayer(GrandmotherzProcessor&);
    ~CableLayer() override;

    // Jacks posés sur le panneau (centre dans le repère de base). Les quatre jacks du MULT sont un seul nœud.
    void addJack(Jack jack, juce::Point<float> centre);
    // Centre du premier jack `jack` posé (tests) ; nullopt s'il n'est pas sur le panneau.
    std::optional<juce::Point<float>> jackCentre(Jack jack) const;

    void paint(juce::Graphics&) override;
    bool hitTest(int x, int y) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    struct Spot
    {
        Jack jack;
        juce::Point<float> centre;
    };
    struct Cable
    {
        Jack from, to;
        int fromSpot = -1, toSpot = -1;
        juce::Colour colour;
    };

    void timerCallback() override;
    void rebuild();
    int spotAt(juce::Point<float>) const;
    int spotFor(Jack, std::vector<int>& multUse) const;
    void removeAll(int spot);
    static juce::Path cablePath(juce::Point<float> a, juce::Point<float> b);
    static void drawCable(juce::Graphics&, juce::Point<float> a, juce::Point<float> b, juce::Colour,
                          bool plugB);

    GrandmotherzProcessor& processor;
    std::vector<Spot> spots;
    std::vector<Cable> cables;
    PatchBay shown;

    // Câble en main : ancré au jack `anchor`, l'autre bout suit la souris.
    int anchor = -1;
    juce::Point<float> loose;
    juce::Colour looseColour;
    int nextColour = 0;
};
} // namespace gmz::ui
