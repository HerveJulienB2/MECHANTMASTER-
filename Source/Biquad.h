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

    // --- Filtres "apparies" (methode de M. Vicanek, 2016) -------------------------------
    // Les poles sont places par invariance impulsionnelle et le numerateur est ajuste pour que
    // le module colle a celui du prototype analogique a 0 Hz, a Nyquist et a la frequence centrale.
    // Contrairement a la transformation bilineaire, la courbe ne se "tasse" pas pres de Nyquist :
    // une cloche a 12 kHz ou un shelf d'air a 16 kHz gardent leur forme analogique a 44,1 kHz.
    enum class Proto { peak, lowShelf, highShelf };

    static BiquadCoeffs matched (Proto type, double fs, double f, double gainDb, double q)
    {
        f = clampF (f, fs);
        const double A = std::pow (10.0, gainDb / 40.0);          // racine du gain lineaire
        const double w0 = 2.0 * pi * f / fs;

        // prototype analogique normalise (s divise par w0), poles : frequence wp, amortissement z
        double wp = 1.0, zeta = 0.5 / q;
        if (type == Proto::peak)          { zeta = 1.0 / (2.0 * A * q); }
        else if (type == Proto::lowShelf)  { wp = 1.0 / std::sqrt (A); }
        else                               { wp = std::sqrt (A); }

        auto analogMag2 = [&] (double W) // |H(jW)|^2, W normalise par w0
        {
            const std::complex<double> s (0.0, W);
            std::complex<double> num, den;
            if (type == Proto::peak)
            {
                num = s * s + s * (A / q) + 1.0;
                den = s * s + s / (A * q) + 1.0;
            }
            else if (type == Proto::lowShelf)
            {
                const double sa = std::sqrt (A) / q;
                num = A * (s * s + sa * s + A);
                den = A * s * s + sa * s + 1.0;
            }
            else
            {
                const double sa = std::sqrt (A) / q;
                num = A * (A * s * s + sa * s + 1.0);
                den = s * s + sa * s + A;
            }
            return std::norm (num / den);
        };

        // poles apparies (exp(sT)), la frequence des poles est bornee sous Nyquist
        const double wpd = std::min (wp * w0, 0.98 * pi);
        BiquadCoeffs k;
        const double e = std::exp (-zeta * wpd);
        if (zeta <= 1.0) k.a1 = -2.0 * e * std::cos (std::sqrt (1.0 - zeta * zeta) * wpd);
        else             k.a1 = -2.0 * e * std::cosh (std::sqrt (zeta * zeta - 1.0) * wpd);
        k.a2 = std::exp (-2.0 * zeta * wpd);

        const double A0 = (1.0 + k.a1 + k.a2) * (1.0 + k.a1 + k.a2);
        const double A1 = (1.0 - k.a1 + k.a2) * (1.0 - k.a1 + k.a2);
        const double A2 = -4.0 * k.a2;
        auto phi = [] (double w, double& p0, double& p1, double& p2)
        {
            const double s2 = std::sin (w * 0.5) * std::sin (w * 0.5);
            p0 = 1.0 - s2; p1 = s2; p2 = 4.0 * p0 * p1;
        };

        const double B0 = analogMag2 (0.0) * A0;
        const double B1 = analogMag2 (pi / w0) * A1;
        const double wm = std::min (w0, 0.8 * pi);
        double p0, p1, p2;
        phi (wm, p0, p1, p2);
        const double target = analogMag2 (wm / w0) * (A0 * p0 + A1 * p1 + A2 * p2);
        const double B2 = (target - B0 * p0 - B1 * p1) / p2;

        const double W = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
        const double disc = W * W + B2;
        if (! (disc >= 0.0) || ! std::isfinite (disc))
            return type == Proto::peak ? peak (fs, f, q, gainDb)
                 : type == Proto::lowShelf ? lowShelf (fs, f, gainDb) : highShelf (fs, f, gainDb);
        k.b0 = 0.5 * (W + std::sqrt (disc));
        k.b1 = 0.5 * (std::sqrt (B0) - std::sqrt (B1));
        k.b2 = -B2 / (4.0 * k.b0);
        return k;
    }

    // Q equivalent a la pente S d'un shelf RBJ
    static double shelfQ (double gainDb, double S)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        return 1.0 / std::sqrt ((A + 1.0 / A) * (1.0 / S - 1.0) + 2.0);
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
