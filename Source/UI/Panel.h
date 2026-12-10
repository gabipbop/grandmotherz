#pragma once

#include "UI/Assets.h"
#include "UI/Cables.h"
#include "UI/Controls.h"

#include <juce_gui_basics/juce_gui_basics.h>

class GrandmotherzProcessor;

// Panneau principal : réplique de l'édition noire (§15 de la spec), dans un repère fixe baseWidth ×
// baseHeight (l'éditeur le met à l'échelle). Fond et commandes rendus dans Blender (Assets, layout.json) ;
// sans eux, cadres vectoriels. La main gauche (GLIDE, PLAY / HOLD / TAP, molettes) et la rangée arrière
// restent dessinées ici.
namespace gmz::ui
{
class Panel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int baseWidth = 1200;
    static constexpr int baseHeight = 580;

    explicit Panel(GrandmotherzProcessor&);
    ~Panel() override;

    // SHIFT : réglage fin des potards et fonctions secondaires de PLAY / HOLD / TAP (TIE / REST / ACCENT).
    void setShift(bool on);
    bool shiftOn() const noexcept { return shift; }

    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    void build();
    void place(juce::Component&, juce::Point<float> centre, float size);
    void addKnob(const char* paramId, juce::Point<float> centre, const Strip*, float size);
    void addArpButton(PanelButton&, const char* id, const char* altId, bool toggles);
    void paintVectorPanel(juce::Graphics&) const;
    void paintLeftHand(juce::Graphics&) const;
    void paintRearRow(juce::Graphics&) const;

    GrandmotherzProcessor& processor;
    Assets assets;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Knob*> knobs;
    std::vector<PanelButton*> buttons;
    Led* arpLed = nullptr;
    Led* lfoLed = nullptr;
    Wheel* pitchWheel = nullptr;
    Wheel* modWheel = nullptr;
    CableLayer cables;
    bool shift = false;
};
} // namespace gmz::ui
