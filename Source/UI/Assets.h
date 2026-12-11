#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Visuels du panneau rendus dans Blender (design/3d-test/README.md) : fond, filmstrips et layout.json,
// compilés dans le plugin (BinaryData). Repère : pixels UI @1x de Panel (baseWidth × baseHeight), centre des
// commandes.
namespace gmz::ui
{
struct Strip
{
    juce::Image image1x, image2x;
    int frames = 1;
    int frame1x = 0, frame2x = 0; // côté d'une image carrée
    float sweepLo = -150.0f, sweepHi = 150.0f;
};

struct ControlInfo
{
    juce::String name, type, strip;
    juce::Point<float> centre;
    float topY = 0.0f, bottomY = 0.0f; // fader
    juce::Array<float> positionsDeg;   // sélecteur : angle de chaque cran
    juce::StringArray positions;       // inverseur : libellés gauche, centre, droite
    bool output = false;               // jack
};

class Assets
{
public:
    Assets();

    // Faux si l'export Blender n'était pas là au moment du build : le panneau reste vectoriel.
    bool loaded() const noexcept { return background1x.isValid() && !controlList.isEmpty(); }

    const Strip* strip(const juce::String& name) const;
    const ControlInfo* control(const juce::String& name) const;
    const juce::Array<ControlInfo>& controls() const noexcept { return controlList; }
    juce::Rectangle<float> backgroundArea() const noexcept { return bgArea; }

    // Image `frame` du filmstrip, centrée sur `centre` (repère de base), en @2x dès que l'écran le demande.
    void drawFrame(juce::Graphics&, const Strip&, int frame, juce::Point<float> centre,
                   float size = 0.0f) const;
    void drawBackground(juce::Graphics&) const;
    // Acier brossé pris dans le fond (bandeau du nom, sans texte), étiré sur `area` : la partie basse du
    // panneau.
    void drawSteel(juce::Graphics&, juce::Rectangle<float> area) const;

private:
    std::map<juce::String, Strip> strips;
    juce::Array<ControlInfo> controlList;
    juce::Image background1x, background2x;
    juce::Rectangle<float> bgArea;
};
} // namespace gmz::ui
