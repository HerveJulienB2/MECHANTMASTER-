#pragma once

#include <cmath>
#include <complex>

// Filtre biquad (formules RBJ), forme transposee directe II, etats en double.
// Les coefficients sont calcules sans allocation : utilisable sur le thread audio.
struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static constexpr double pi = 3.14159265358979323846;

    static BiquadCoeffs peak (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * clampF (f, fs) / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        return norm (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
    }

    // shelf avec pente S ; S < 1 donne la petite bosse/creux caracteristique des EQ de console
    static BiquadCoeffs lowShelf (double fs, double f, double gainDb, double S = 0.7)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * clampF (f, fs) / fs;
        const double c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt ((A + 1.0 / A) * (1.0 / S - 1.0) + 2.0);
        const double sa = 2.0 * std::sqrt (A) * alpha;
        return norm (A * ((A + 1) - (A - 1) * c + sa),
                     2 * A * ((A - 1) - (A + 1) * c),
                     A * ((A + 1) - (A - 1) * c - sa),
                     (A + 1) + (A - 1) * c + sa,
                     -2 * ((A - 1) + (A + 1) * c),
                     (A + 1) + (A - 1) * c - sa);
    }

    static BiquadCoeffs highShelf (double fs, double f, double gainDb, double S = 0.7)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * clampF (f, fs) / fs;
        const double c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt ((A + 1.0 / A) * (1.0 / S - 1.0) + 2.0);
        const double sa = 2.0 * std::sqrt (A) * alpha;
        return norm (A * ((A + 1) + (A - 1) * c + sa),
                     -2 * A * ((A - 1) + (A + 1) * c),
                     A * ((A + 1) + (A - 1) * c - sa),
                     (A + 1) - (A - 1) * c + sa,
                     2 * ((A - 1) - (A + 1) * c),
                     (A + 1) - (A - 1) * c - sa);
    }

    static BiquadCoeffs highPass (double fs, double f, double q = 0.7071)
    {
        const double w = 2.0 * pi * clampF (f, fs) / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    // module de la reponse a la frequence f (pour l'affichage de la courbe)
    double magnitude (double f, double fs) const
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * pi * f / fs);
        const auto num = b0 + b1 * z + b2 * z * z;
        const auto den = 1.0 + a1 * z + a2 * z * z;
        return std::abs (num / den);
    }

private:
    static double clampF (double f, double fs) { return f < 5.0 ? 5.0 : (f > fs * 0.49 ? fs * 0.49 : f); }

    static BiquadCoeffs norm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        BiquadCoeffs k;
        k.b0 = b0 / a0; k.b1 = b1 / a0; k.b2 = b2 / a0; k.a1 = a1 / a0; k.a2 = a2 / a0;
        return k;
    }
};

struct Biquad
{
    BiquadCoeffs k;
    double z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    inline float process (float xf, int ch) noexcept
    {
        const double x = xf;
        const double y = k.b0 * x + z1[ch];
        z1[ch] = k.b1 * x - k.a1 * y + z2[ch];
        z2[ch] = k.b2 * x - k.a2 * y;
        return (float) y;
    }
};

// Filtre passe-bas a un pole (coefficient precalcule).
struct OnePole
{
    float a = 0.0f, z[2] {};
    void setCutoff (double f, double fs) { a = (float) std::exp (-2.0 * BiquadCoeffs::pi * f / fs); }
    void reset() { z[0] = z[1] = 0.0f; }
    inline float lp (float x, int ch) noexcept { z[ch] = x + a * (z[ch] - x); return z[ch]; }
};
