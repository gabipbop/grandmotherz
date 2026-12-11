#pragma once

#include "UI/Assets.h"

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>

// Commandes du panneau dessinées avec les filmstrips de Blender et reliées aux paramètres APVTS. Chaque
// commande est posée dans le repère de base de Panel, centrée sur la position de layout.json ; sans visuels
// (export absent), elle se dessine en vectoriel simple.
namespace gmz::ui
{
// Potard : glisser vertical (fin avec SHIFT ou Maj), double-clic = valeur par défaut, molette de la souris.
class Knob final : public juce::Slider
{
public:
    Knob(const Assets&, const Strip*, juce::RangedAudioParameter&, float diameter);
    void setFine(bool fine); // SHIFT verrouillé ; Maj tenue pendant le glisser fait de même
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    bool hitTest(int x, int y) override;

private:
    const Assets& assets;
    bool fineLatched = false;
    const Strip* strip;
    juce::SliderParameterAttachment attachment;
};

// Fader SUSTAIN : le capuchon suit la souris sur la course top_y → bottom_y.
class Fader final : public juce::Slider
{
public:
    Fader(const Assets&, const Strip*, juce::RangedAudioParameter&, float travel);
    void paint(juce::Graphics&) override;

private:
    const Assets& assets;
    const Strip* strip;
    float travel;
    juce::SliderParameterAttachment attachment;
};

// Sélecteur rotatif à crans (OCTAVE, WAVEFORM) : clic à gauche / à droite, glisser ou molette.
class Selector final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Selector(const Assets&, const Strip*, juce::RangedAudioParameter&, juce::Array<float> positionsDeg);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void step(int delta);
    int index() const;

    const Assets& assets;
    const Strip* strip;
    juce::RangedAudioParameter& param;
    juce::Array<float> degrees;
    juce::ParameterAttachment attachment;
    int dragStartIndex = 0;
    bool dragged = false;
};

// Inverseur à trois positions : `toParam[position]` = choix du paramètre (gauche, centre, droite).
class Toggle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Toggle(const Assets&, const Strip*, juce::RangedAudioParameter&, std::array<int, 3> toParam);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    int position() const;

    const Assets& assets;
    const Strip* strip;
    juce::RangedAudioParameter& param;
    std::array<int, 3> toParam;
    juce::ParameterAttachment attachment;
};

// Bouton rouge (SYNC, PLAY, HOLD, TAP…) : le comportement est donné par la commande qui le pose.
class PanelButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    PanelButton(const Assets&, const Strip*, float diameter);
    std::function<void()> onPress, onRelease;
    std::function<bool()> isLit;
    void refresh(); // redessine si l'état allumé a changé (timer du panneau)
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool hitTest(int x, int y) override;

private:
    const Assets& assets;
    const Strip* strip;
    float diameter;
    bool shownLit = false;
};

// LED rouge : son état est lu par le panneau (timer) et ne se redessine que s'il change.
class Led final : public juce::Component
{
public:
    Led(const Assets&, const Strip*);
    void setOn(bool on);
    void paint(juce::Graphics&) override;

private:
    const Assets& assets;
    const Strip* strip;
    bool lit = false;
};

// Molette PITCH (revient au centre) ou MOD : suit la souris, et le MIDI reçu (valeur affichée).
class Wheel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel(juce::RangedAudioParameter&, bool springBack);
    void showValue(float value); // −1..1 (PITCH) ou 0..1 (MOD)
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    juce::RangedAudioParameter& param;
    bool springBack;
    float shown = 0.0f;
    float dragStart = 0.0f;
    juce::ParameterAttachment attachment;
};
} // namespace gmz::ui
