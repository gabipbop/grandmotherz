#include "UI/Panel.h"

#include "Parameters.h"
#include "PluginProcessor.h"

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

static void paintModules(juce::Graphics& g)
{
    for (const auto& m : modules)
        drawFrame(g, toBase(m), m.title);
}

static void paintNameBand(juce::Graphics& g)
{
    const juce::Rectangle<float> band{margin, moduleBottom + 4.0f, Panel::baseWidth - 2.0f * margin,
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

namespace
{
// Main gauche et rangée arrière (repère de base) : mêmes positions pour le dessin et les commandes.
constexpr float bottomHeight = static_cast<float>(Panel::baseHeight) - bottomTop - 14.0f;
const juce::Rectangle<float> leftHand{margin, bottomTop + 4.0f, 300.0f, bottomHeight};
const juce::Point<float> glideCentre{leftHand.getX() + 42.0f, leftHand.getY() + 58.0f};
juce::Point<float> buttonCentre(int i)
{
    return {leftHand.getX() + 92.0f + 46.0f * static_cast<float>(i), leftHand.getY() + 40.0f};
}
juce::Rectangle<float> wheelArea(int i)
{
    return {leftHand.getX() + 226.0f + 42.0f * static_cast<float>(i), leftHand.getY() + 12.0f, 24.0f,
            leftHand.getHeight() - 40.0f};
}

constexpr float rearX = margin + 310.0f;
const juce::Rectangle<float> rearRow{rearX, bottomTop + 4.0f,
                                     static_cast<float>(Panel::baseWidth) - margin - rearX, bottomHeight};
juce::Point<float> rearCentre(int i)
{
    return {rearRow.getX() + rearRow.getWidth() / 8.0f * (static_cast<float>(i) + 0.5f),
            rearRow.getCentreY() + 4.0f};
}

// Noms des commandes de la scène Blender (layout.json) → paramètres APVTS.
struct Named
{
    const char* name;
    const char* param;
};
constexpr Named knobParams[] = {{"k_arp_rate", params::arpRate},      {"k_lfo_rate", params::lfoRate},
                                {"k_pitch_amt", params::lfoPitchAmt}, {"k_cutoff_amt", params::lfoCutoffAmt},
                                {"k_pw_amt", params::lfoPwAmt},       {"k_osc2_freq", params::osc2Freq},
                                {"k_mix1", params::mixOsc1},          {"k_mix2", params::mixOsc2},
                                {"k_noise", params::mixNoise},        {"k_hpf", params::hpfCutoff},
                                {"k_att", params::attenuator},        {"k_cutoff", params::cutoff},
                                {"k_envamt", params::envAmt},         {"k_res", params::resonance},
                                {"k_attack", params::attack},         {"k_decay", params::decay},
                                {"k_release", params::release},       {"k_volume", params::volume},
                                {"k_mix", params::reverbMix}};
constexpr Named selectorParams[] = {{"s_lfo_wave", params::lfoWave},
                                    {"s_osc1_oct", params::osc1Octave},
                                    {"s_osc2_oct", params::osc2Octave},
                                    {"s_osc1_wave", params::osc1Wave},
                                    {"s_osc2_wave", params::osc2Wave}};
struct NamedToggle
{
    const char* name;
    const char* param;
    std::array<int, 3> toParam; // gauche, centre, droite → choix du paramètre
};
constexpr NamedToggle toggleParams[] = {
    {"t_mode", params::arpMode, {0, 1, 2}},
    {"t_dir", params::arpDirection, {0, 1, 2}},
    {"t_octseq", params::arpOctSeq, {0, 1, 2}},
    {"t_kbd", params::kbdTrack, {1, 0, 2}}, // 1:2 / OFF / 1:1 sur le panneau
    {"t_vca", params::vcaMode, {0, 1, 2}}};
struct NamedJack
{
    const char* name;
    Jack jack;
};
constexpr NamedJack panelJacks[] = {{"j_kb_out", Jack::of(Out::kb)},
                                    {"j_gate", Jack::of(Out::gate)},
                                    {"j_vel", Jack::of(Out::kbVel)},
                                    {"j_rate_in", Jack::of(In::lfoRate)},
                                    {"j_lfo_out", Jack::of(Out::lfoWave)},
                                    {"j_sync_in", Jack::of(In::lfoSync)},
                                    {"j_sh_out", Jack::of(Out::sampleHold)},
                                    {"j_osc1_out", Jack::of(Out::osc1Wave)},
                                    {"j_osc1_pitch", Jack::of(In::osc1Pitch)},
                                    {"j_pwm", Jack::of(In::osc1Pwm)},
                                    {"j_osc2_out", Jack::of(Out::osc2Wave)},
                                    {"j_osc2_pitch", Jack::of(In::osc2Pitch)},
                                    {"j_linfm", Jack::of(In::osc2LinFm)},
                                    {"j_mix_osc1", Jack::of(In::mixOsc1)},
                                    {"j_mix_osc2", Jack::of(In::mixOsc2)},
                                    {"j_noise", Jack::of(In::mixNoise)},
                                    {"j_mix_out", Jack::of(Out::mixer)},
                                    {"j_mult0", Jack::mult(0)},
                                    {"j_mult1", Jack::mult(0)},
                                    {"j_mult2", Jack::mult(0)},
                                    {"j_mult3", Jack::mult(0)},
                                    {"j_hpf_in", Jack::of(In::hpf)},
                                    {"j_hpf_out", Jack::of(Out::hpf)},
                                    {"j_att_in", Jack::of(In::att)},
                                    {"j_att_out", Jack::of(Out::att)},
                                    {"j_filter_in", Jack::of(In::filter)},
                                    {"j_filter_out", Jack::of(Out::filter)},
                                    {"j_envamt_in", Jack::of(In::envAmt)},
                                    {"j_cutoff_in", Jack::of(In::cutoff)},
                                    {"j_trig", Jack::of(In::trigger)},
                                    {"j_env_pos", Jack::of(Out::envPos)},
                                    {"j_env_neg", Jack::of(Out::envNeg)},
                                    {"j_vca_amt", Jack::of(In::vcaAmt)},
                                    {"j_vca_in", Jack::of(In::vca)},
                                    {"j_rev_in", Jack::of(In::reverb)}};
// Rangée arrière : FINE TUNE (potard), puis les jacks ; INSTRUMENT IN n'a pas d'équivalent dans le moteur.
constexpr const char* rearLabels[] = {"FINE TUNE", "CLOCK IN",     "ON / OFF IN", "RESET IN",
                                      "CLOCK OUT", "EURORACK OUT", "REVERB OUT",  "INSTRUMENT IN"};
constexpr Jack rearJacks[] = {Jack::of(In::clock),  Jack::of(In::onOff),     Jack::of(In::reset),
                              Jack::of(Out::clock), Jack::of(Out::eurorack), Jack::of(Out::reverb)};

template <typename Table> const char* lookup(const Table& table, const juce::String& name)
{
    for (const auto& t : table)
        if (name == t.name)
            return t.param;
    return nullptr;
}

juce::RangedAudioParameter& parameter(GrandmotherzProcessor& p, const char* id)
{
    auto* r = p.getState().getParameter(id);
    jassert(r != nullptr);
    return *r;
}

bool isOn(GrandmotherzProcessor& p, const char* id)
{
    return parameter(p, id).getValue() > 0.5f;
}
} // namespace

Panel::Panel(GrandmotherzProcessor& p) : processor(p), cables(p)
{
    setSize(baseWidth, baseHeight);
    build();
    cables.setBounds(getLocalBounds());
    addAndMakeVisible(cables);
    startTimerHz(30);
}

Panel::~Panel()
{
    stopTimer();
}

void Panel::place(juce::Component& c, juce::Point<float> centre, float size)
{
    c.setBounds(juce::Rectangle<float>{size, size}.withCentre(centre).getSmallestIntegerContainer());
    addAndMakeVisible(c);
}

void Panel::addKnob(const char* paramId, juce::Point<float> centre, const Strip* strip, float size)
{
    auto knob = std::make_unique<Knob>(assets, strip, parameter(processor, paramId), size);
    place(*knob, centre, size);
    knobs.push_back(knob.get());
    owned.push_back(std::move(knob));
}

// Boutons de l'ARP / SEQ. PLAY et HOLD basculent leur paramètre ; TAP est momentané. Avec SHIFT (et en REC
// pour PLAY / HOLD, comme sur le panneau), appui momentané sur la fonction secondaire : TIE, REST, ACCENT.
void Panel::addArpButton(PanelButton& b, const char* id, const char* altId, bool toggles)
{
    auto press = [this, id, altId, toggles](bool down)
    {
        auto& mode = parameter(processor, params::arpMode);
        const bool rec = juce::roundToInt(mode.convertFrom0to1(mode.getValue())) == 2;
        const bool alt = shift || (toggles && rec);
        auto& prm = parameter(processor, alt ? altId : id);
        if (toggles && !alt)
        {
            if (down)
            {
                prm.beginChangeGesture();
                prm.setValueNotifyingHost(prm.getValue() > 0.5f ? 0.0f : 1.0f);
                prm.endChangeGesture();
            }
            return;
        }
        if (down)
            prm.beginChangeGesture();
        prm.setValueNotifyingHost(down ? 1.0f : 0.0f);
        if (!down)
            prm.endChangeGesture();
    };
    b.onPress = [press] { press(true); };
    b.onRelease = [press] { press(false); };
}

void Panel::build()
{
    const auto* knobStrip = assets.strip("knob");
    const float knobSize = knobStrip != nullptr ? static_cast<float>(knobStrip->frame1x) : 56.0f;

    for (const auto& c : assets.controls())
    {
        const auto* strip = assets.strip(c.strip);
        const float size = strip != nullptr ? static_cast<float>(strip->frame1x) : 48.0f;
        if (c.type == "knob")
        {
            if (const auto* id = lookup(knobParams, c.name))
                addKnob(id, c.centre, strip, size);
        }
        else if (c.type == "selector")
        {
            if (const auto* id = lookup(selectorParams, c.name))
            {
                auto s = std::make_unique<Selector>(assets, strip, parameter(processor, id), c.positionsDeg);
                place(*s, c.centre, size);
                owned.push_back(std::move(s));
            }
        }
        else if (c.type == "toggle")
        {
            for (const auto& t : toggleParams)
                if (c.name == t.name)
                {
                    auto s =
                        std::make_unique<Toggle>(assets, strip, parameter(processor, t.param), t.toParam);
                    place(*s, c.centre, size);
                    owned.push_back(std::move(s));
                }
        }
        else if (c.type == "button" && c.name == "b_sync")
        {
            auto b = std::make_unique<PanelButton>(assets, strip, size);
            b->isLit = [this] { return isOn(processor, params::oscSync); };
            b->onPress = [this]
            {
                auto& prm = parameter(processor, params::oscSync);
                prm.beginChangeGesture();
                prm.setValueNotifyingHost(prm.getValue() > 0.5f ? 0.0f : 1.0f);
                prm.endChangeGesture();
            };
            b->setTooltip("SYNC");
            place(*b, c.centre, size);
            buttons.push_back(b.get());
            owned.push_back(std::move(b));
        }
        else if (c.type == "led")
        {
            auto led = std::make_unique<Led>(assets, strip);
            (c.name == "led_arp" ? arpLed : lfoLed) = led.get();
            place(*led, c.centre, strip != nullptr ? size : 10.0f);
            owned.push_back(std::move(led));
        }
        else if (c.type == "fader" && c.name == "f_sustain")
        {
            const float travel = c.bottomY - c.topY;
            auto f = std::make_unique<Fader>(assets, strip, parameter(processor, params::sustain), travel);
            f->setBounds(juce::Rectangle<float>{size, travel + size}
                             .withCentre({c.centre.x, (c.topY + c.bottomY) * 0.5f})
                             .getSmallestIntegerContainer());
            addAndMakeVisible(*f);
            owned.push_back(std::move(f));
        }
        else if (c.type == "jack")
        {
            for (const auto& j : panelJacks)
                if (c.name == j.name)
                    cables.addJack(j.jack, c.centre);
        }
    }

    // Main gauche : GLIDE, PLAY (TIE) / HOLD (REST) / TAP (ACCENT), molettes.
    addKnob(params::glide, glideCentre, knobStrip, knobSize);
    const auto* buttonStrip = assets.strip("button");
    const float buttonSize = buttonStrip != nullptr ? static_cast<float>(buttonStrip->frame1x) : 44.0f;
    const char* main[] = {params::arpPlay, params::arpHold, params::arpTap};
    const char* alt[] = {params::arpTie, params::arpRest, params::arpAccent};
    const char* tips[] = {"PLAY (TIE)", "HOLD (REST)", "TAP (ACCENT)"};
    for (int i = 0; i < 3; ++i)
    {
        auto b = std::make_unique<PanelButton>(assets, buttonStrip, buttonSize);
        const char* id = main[i];
        const char* altId = alt[i];
        b->isLit = [this, id, altId] { return isOn(processor, id) || isOn(processor, altId); };
        addArpButton(*b, id, altId, i < 2);
        b->setTooltip(tips[i]);
        place(*b, buttonCentre(i), buttonSize);
        buttons.push_back(b.get());
        owned.push_back(std::move(b));
    }
    for (int i = 0; i < 2; ++i)
    {
        auto w = std::make_unique<Wheel>(parameter(processor, i == 0 ? params::pitchWheel : params::modWheel),
                                         i == 0);
        w->setBounds(wheelArea(i).getSmallestIntegerContainer());
        addAndMakeVisible(*w);
        (i == 0 ? pitchWheel : modWheel) = w.get();
        owned.push_back(std::move(w));
    }

    // Rangée arrière : FINE TUNE et les jacks d'horloge, d'Eurorack et de reverb.
    addKnob(params::fineTune, rearCentre(0), knobStrip, knobSize);
    for (int i = 0; i < 6; ++i)
        cables.addJack(rearJacks[i], rearCentre(i + 1));
}

void Panel::setShift(bool on)
{
    shift = on;
    for (auto* k : knobs)
        k->setFine(on);
}

void Panel::timerCallback()
{
    if (arpLed != nullptr)
        arpLed->setOn(processor.arpLedOn());
    if (lfoLed != nullptr)
        lfoLed->setOn(processor.lfoLedOn());
    pitchWheel->showValue(processor.shownPitchWheel());
    modWheel->showValue(processor.shownModWheel());
    for (auto* b : buttons)
        b->refresh();
}

void Panel::paint(juce::Graphics& g)
{
    const juce::Rectangle<float> all{0.0f, 0.0f, static_cast<float>(baseWidth),
                                     static_cast<float>(baseHeight)};
    g.setGradientFill(juce::ColourGradient(colours::panel.brighter(0.015f), 0.0f, 0.0f, colours::panel, 0.0f,
                                           all.getHeight(), false));
    g.fillAll();
    g.setColour(colours::panelEdge);
    g.drawRect(all, 3.0f);

    if (assets.loaded())
    {
        assets.drawBackground(g);
        assets.drawSteel(g, {margin, bottomTop, static_cast<float>(baseWidth) - 2.0f * margin,
                             static_cast<float>(baseHeight) - bottomTop - margin});
    }
    else
        paintVectorPanel(g);
    paintLeftHand(g);
    paintRearRow(g);
}

void Panel::paintVectorPanel(juce::Graphics& g) const
{
    paintModules(g);
    paintNameBand(g);
}

void Panel::paintLeftHand(juce::Graphics& g) const
{
    g.setColour(colours::frame);
    g.drawRoundedRectangle(leftHand, 5.0f, 1.2f);
    g.setColour(colours::silk);
    g.setFont(silkFont(9.0f));
    g.drawText("GLIDE",
               juce::Rectangle<float>{80.0f, 12.0f}.withCentre(glideCentre + juce::Point<float>{0.0f, 34.0f}),
               juce::Justification::centred);

    const char* labels[] = {"PLAY", "HOLD", "TAP"};
    const char* alt[] = {"(TIE)", "(REST)", "(ACCENT)"};
    for (int i = 0; i < 3; ++i)
    {
        const auto c = buttonCentre(i);
        g.setFont(silkFont(9.0f));
        g.drawText(labels[i],
                   juce::Rectangle<float>{44.0f, 11.0f}.withCentre(c + juce::Point<float>{0.0f, 26.0f}),
                   juce::Justification::centred);
        g.setFont(silkFont(7.5f, false));
        g.drawText(alt[i],
                   juce::Rectangle<float>{44.0f, 10.0f}.withCentre(c + juce::Point<float>{0.0f, 37.0f}),
                   juce::Justification::centred);
    }

    const char* wheels[] = {"PITCH", "MOD"};
    g.setFont(silkFont(9.0f));
    for (int i = 0; i < 2; ++i)
    {
        const auto w = wheelArea(i);
        g.drawText(wheels[i], w.withY(w.getBottom() + 6.0f).withHeight(12.0f).expanded(10.0f, 0.0f),
                   juce::Justification::centred);
    }
}

void Panel::paintRearRow(juce::Graphics& g) const
{
    drawFrame(g, rearRow, "REAR PANEL");
    const float step = rearRow.getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i)
    {
        const auto c = rearCentre(i);
        const bool output = i >= 4 && i <= 6;
        if (i > 0)
        {
            // Jack : écrou, collerette, trou.
            g.setColour(juce::Colour(0xff9a9a9a));
            g.fillEllipse(juce::Rectangle<float>{17.0f, 17.0f}.withCentre(c));
            g.setColour(juce::Colour(0xff2a2a2a));
            g.drawEllipse(juce::Rectangle<float>{17.0f, 17.0f}.withCentre(c), 1.0f);
            g.setColour(juce::Colours::black);
            g.fillEllipse(juce::Rectangle<float>{8.0f, 8.0f}.withCentre(c));
        }
        const juce::Rectangle<float> label{c.x - step / 2.0f + 4.0f, c.y - 38.0f, step - 8.0f, 12.0f};
        g.setColour(colours::silk);
        if (output)
        {
            // Sorties : cartouche inversé, comme sur le panneau d'origine.
            g.fillRoundedRectangle(label, 2.0f);
            g.setColour(colours::panel);
        }
        g.setFont(silkFont(8.5f));
        g.drawText(rearLabels[i], label, juce::Justification::centred);
    }
}
} // namespace gmz::ui
