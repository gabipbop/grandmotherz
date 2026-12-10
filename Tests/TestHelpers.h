#pragma once

#include <cmath>
#include <vector>

// Mesures simples sur des signaux rendus (tests seulement).
namespace gmz::test
{
// Fréquence par passages à zéro montants, interpolés linéairement. -1 si moins de 3 passages.
inline double measureFrequency(const std::vector<float>& x, double sampleRate, std::size_t from = 0)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    for (std::size_t i = std::max<std::size_t>(from, 1); i < x.size(); ++i)
    {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double frac = static_cast<double>(x[i - 1]) / static_cast<double>(x[i - 1] - x[i]);
            const double t = static_cast<double>(i - 1) + frac;
            if (count == 0)
                first = t;
            last = t;
            ++count;
        }
    }
    if (count < 3)
        return -1.0;
    return static_cast<double>(count - 1) * sampleRate / (last - first);
}

inline double rms(const std::vector<float>& x, std::size_t from = 0, std::size_t to = 0)
{
    if (to == 0 || to > x.size())
        to = x.size();
    double acc = 0.0;
    for (std::size_t i = from; i < to; ++i)
        acc += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return to > from ? std::sqrt(acc / static_cast<double>(to - from)) : 0.0;
}

inline double cents(double a, double b)
{
    return 1200.0 * std::log2(a / b);
}
} // namespace gmz::test
