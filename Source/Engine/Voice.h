#pragma once

#include "DSP/Adsr.h"
#include "DSP/Glide.h"
#include "DSP/Ladder.h"
#include "DSP/Utilities.h"
#include "DSP/Vco.h"
#include "Patch/PatchBay.h"

#include <cstdint>

// Une voix complète (§3.5) : glide, OSC 1 et OSC 2 (sync, LIN FM, PWM), bruit, mixeur, ladder, ADSR, VCA.
// Normalisations câblées en dur (§2) : KB CV → OSC 1+2 et KBD TRACK, OSC/NOISE → mixeur → filtre → VCA,
// GATE → ADSR. En MONO une seule voix sert ; en POLY chaque note a la sienne, avec son drift et sa
// Pitch Variance indépendants.
namespace gmz
{
enum class VcaMode
{
    env,
    kbRelease,
    drone
};

// Réglages globaux du firmware 1.1.3 qui touchent la voix (state, non automatisables).
struct VoiceSettings
{
    dsp::GlideType glideType = dsp::GlideType::lcr;
    bool gatedGlide = true;
    bool multiTrigSlow = false;
    float pitchVarianceCents = 0.0f; // 0 = off, jusqu'à ±40 cents
    bool drift = true;
};

// Valeurs du panneau, déjà lissées et converties, communes à toutes les voix pour un échantillon.
struct VoiceFrame
{
    float osc1Octave = -1.0f; // octaves (32′ = −2 … 4′ = +1, 8′ = 0)
    float osc2Octave = 0.0f;  // octaves (16′ = −1 … 2′ = +2)
    float osc2Semitones = 0.0f;
    float fineSemitones = 0.0f;
    dsp::Wave osc1Wave = dsp::Wave::saw;
    dsp::Wave osc2Wave = dsp::Wave::square;
    bool sync = false;
    float mixOsc1 = 0.5f, mixOsc2 = 0.5f, mixNoise = 0.0f;
    float cutoffVolts = 0.0f; // knob CUTOFF en volts (1 V/oct)
    float resonance = 0.2f;
    float kbdTrack = 0.5f; // 0, 0,5 ou 1
    float envAmtOctaves = 0.0f;
    VcaMode vcaMode = VcaMode::env;
    // MODULATION (LFO × profondeur × molette MOD) et molette PITCH, communes à toutes les voix.
    float lfoPitchOctaves = 0.0f;  // OSC 1 et OSC 2
    float lfoCutoffVolts = 0.0f;   // 1 V/oct
    float lfoPulseWidth = 0.0f;    // écart de rapport cyclique (carré et impulsion)
    float bendOctaves = 0.0f;      // OSC 1 et OSC 2 (et KB OUT, comme le clavier)
    float kbOutOffsetVolts = 0.0f; // KB OUT : 0 (−5..+5 V) ou +5 V (0..+10 V)
    bool local = true;             // LOCAL OFF : le clavier ne joue plus les VCO ni le KBD TRACK (§14)
};

class Voice
{
public:
    void prepare(double sampleRate, uint32_t seed) noexcept;
    void reset() noexcept;
    void setEnvelope(float attack, float decay, float sustain, float release) noexcept;

    // Événements venus de l'allocateur.
    //  legato : une autre touche était tenue (sert au Legato Glide)
    //  gapSeconds : coupure du gate avant la relance (Multi Trig), 0 = relance immédiate
    void startNote(int note, bool legato, float gapSeconds, float glideSeconds, bool legatoGlide,
                   const VoiceSettings& s) noexcept;
    void changeNote(int note, float glideSeconds,
                    const VoiceSettings& s) noexcept; // legato sans redéclenchement
    void release() noexcept;

    // Un échantillon de la voix. Les entrées de patch sont lues dans `in` (normalisations si rien n'est
    // patché) ; les sorties par voix (GATE, KB, OSC, MIXER, FILTER, ±ENV) sont écrites dans `out`, KB VEL
    // y est déjà écrit par le moteur. Une entrée qui lit une sortie calculée plus loin dans la voix voit la
    // valeur de l'échantillon précédent (feedback à un échantillon).
    float processSample(const VoiceFrame& f, const VoiceSettings& s, const JackReader& in,
                        OutVolts& out) noexcept;
    float processSample(const VoiceFrame& f, const VoiceSettings& s) noexcept; // sans câble

    // TRIGGER IN patché : l'ADSR suit le câble et non plus le GATE du clavier.
    void setExternalTrigger(bool on) noexcept;

    bool isSounding(VcaMode mode) const noexcept;
    bool isGateOn() const noexcept { return gate; }
    int getNote() const noexcept { return note; }
    float keyboardVolts() const noexcept { return glide.value(); }
    void setVelocity(float v) noexcept { velocity = v; }
    float getVelocity() const noexcept { return velocity; } // 0..1, pour KB VEL OUT
    // Dernières tensions calculées (mesures et UI) : hauteur d'OSC 1 et coupure du filtre, en volts.
    float osc1Volts() const noexcept { return lastOsc1Volts; }
    float cutoffVolts() const noexcept { return lastCutoffVolts; }

private:
    struct Drift
    {
        dsp::Rng rng;
        float target = 0.0f, value = 0.0f, coeff = 0.0f;
        int counter = 0, period = 1;
        float processSample() noexcept
        {
            if (--counter <= 0)
            {
                counter = period;
                target = rng.bipolar();
            }
            value += coeff * (target - value);
            return value;
        }
    };

    void newVariance(const VoiceSettings& s) noexcept;
    void glideTo(int newNote, float glideSeconds, bool allowGlide, const VoiceSettings& s) noexcept;

    double sr = 192000.0;
    dsp::Vco osc1, osc2;
    dsp::Rng noise{1u};
    dsp::Rng variance{2u};
    Drift drift1, drift2;
    dsp::Glide glide;
    dsp::Ladder ladder;
    dsp::Adsr env;   // ADSR : filtre, et VCA en mode ENV
    dsp::Adsr kbEnv; // VCA en mode KB RLS : attaque instantanée, release de l'ADSR
    int note = -1;
    bool gate = false;
    bool externalTrigger = false;
    GateDetector trigger;
    int gapSamples = 0;
    float varianceSemitones = 0.0f;
    float velocity = 0.0f;
    float lastOsc1Volts = 0.0f, lastCutoffVolts = 0.0f;
};
} // namespace gmz
