#pragma once

#include "DSP/Utilities.h"

#include <cstdint>
#include <vector>

// Reverb à ressort (§9) : cuve à 2 ressorts, modèle paramétrique d'après Välimäki, Parker et Abel,
// « Parametric spring reverberation effect » (JAES, 2010). Tourne à la fréquence de base (pas au ×4).
//
//   REVERB IN (V) → transducteur (passe-bande ~100 Hz–5 kHz) → driver légèrement saturé
//     → (+ choc) → ressorts A et B en parallèle → moyenne → capteur (post-filtre) → REVERB OUT (V)
//
// Chaque ressort = deux boucles de retard :
//  - chirps graves : cascade d'allpass étirés H(z^K) = (a + z^-K)/(1 + a z^-K), K = fs / (2 fC), puis
//    passe-bas à fC (absorption), retour à travers la ligne principale (aller-retour 46 ou 53 ms) ;
//  - chirps aigus : cascade d'allpass d'ordre 1 à coefficient négatif, passe-haut à fC, boucle plus courte.
// La sortie est prise à mi-chemin de la ligne (trajet d'un bout à l'autre du ressort), les échos suivent à
// chaque aller-retour. Une modulation infime de la longueur évite la sonorité figée d'un retard numérique.
// Toute la mémoire est réservée dans prepare() : aucun appel d'allocation pendant processSample().
namespace gmz::dsp
{
class SpringReverb
{
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    // Injecte une impulsion large bande dans les ressorts, comme une cuve qu'on cogne.
    void shock() noexcept;

    // REVERB IN (V) → REVERB OUT (V), 100 % mouillé.
    float processSample(float volts) noexcept;

private:
    // M allpass étirés (même K) partageant un index circulaire : buffer [K][M].
    class AllpassCascade
    {
    public:
        void prepare(int sections, int stretch, float coeff);
        void reset() noexcept;
        float process(float x) noexcept;

    private:
        std::vector<float> state;
        int m = 0, k = 1, index = 0;
        float a = 0.0f;
    };

    class Delay
    {
    public:
        void prepare(int maxSamples);
        void reset() noexcept;
        void write(float x) noexcept;
        float read(float delaySamples) const noexcept; // interpolation linéaire

    private:
        std::vector<float> buffer;
        int mask = 0, writeIndex = 0;
    };

    struct Loop
    {
        AllpassCascade dispersion;
        Svf absorption;
        Delay line;
        float length = 1.0f; // aller-retour, en échantillons
        float gain = 0.0f;
        bool highPass = false;

        float process(float x, float modSamples) noexcept;
    };

    struct Spring
    {
        Loop low, high;
        double modPhase = 0.0, modInc = 0.0;
        float modDepth = 0.0f;
        float process(float x) noexcept;
    };

    void prepareSpring(Spring& s, float delaySeconds, float dispersion, float modHz);

    double sr = 48000.0;
    Svf preLow, preHigh, postLow, postHigh;
    Spring a, b;
    Rng shockNoise{0xC0FFEEu};
    int shockRemaining = 0, shockLength = 1;
};
} // namespace gmz::dsp
