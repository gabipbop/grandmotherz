#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Panneau principal : réplique de l'édition noire (§15 de la spec). Dessiné dans un repère fixe
// baseWidth × baseHeight puis mis à l'échelle, pour rester net à toutes les tailles.
// Phase 2 (squelette) : cadres des modules, bandeau du nom, main gauche et rangée arrière, sans contrôles.
namespace gmz::ui
{
class Panel final : public juce::Component
{
public:
    static constexpr int baseWidth = 1200;
    static constexpr int baseHeight = 580;

    void paint(juce::Graphics&) override;

private:
    void paintModules(juce::Graphics&) const;
    void paintNameBand(juce::Graphics&) const;
    void paintLeftHand(juce::Graphics&) const;
    void paintRearRow(juce::Graphics&) const;
};
} // namespace gmz::ui
