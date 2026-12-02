#pragma once

#include "Racks.h"

//==============================================================================
// Auto-gain : compare la sonie (ponderation K approchee, fenetre glissante d'environ 1,5 s)
// avant et apres un traitement et corrige l'ecart, lentement, pour juger un reglage a volume egal.
// Le gain est borne a +/-18 dB et fige quand le signal d'entree est trop faible (silence, fins de morceau).
class AutoGain
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // ponderation : passe-haut 2e ordre 60 Hz + plateau aigu +4 dB (proche de la courbe K)
        for (auto* w : { &wIn, &wOut })
        {
            w->hp.k = BiquadCoeffs::highPass (fs, 60.0, 0.5);
            w->sh.k = BiquadCoeffs::highShelf (fs, 1500.0, 4.0, 1.0);
        }
        emaA = (float) std::exp (-1.0 / (1.5 * fs));
        gainA = (float) std::exp (-(double) chunk / (0.4 * fs));
        amountA = (float) std::exp (-(double) chunk / (0.08 * fs));
        reset();
    }

    void reset()
    {
        for (auto* w : { &wIn, &wOut }) { w->hp.reset(); w->sh.reset(); w->energy = 0.0; }
        gainDb = 0.0f; lastGain = 1.0f; amountSm = 0.0f;
    }

    // mesure l'entree (a appeler avant le traitement)
    void measureIn (const juce::AudioBuffer<float>& b, int n)  { measure (wIn, b, n); }

    // mesure la sortie puis applique la correction ; amount de 0 (rien) a 1 (correction complete)
    void apply (juce::AudioBuffer<float>& b, int n, float amount)
    {
        measure (wOut, b, n);
        auto* L = b.getWritePointer (0);
        auto* R = b.getWritePointer (1);

        for (int start = 0; start < n; start += chunk)
        {
            const int len = std::min (chunk, n - start);
            const double ein = wIn.energy, eout = wOut.energy;
            float target = gainDb;
            if (ein > 1.0e-7 && eout > 1.0e-9)                       // au-dessus d'environ -70 dB
                target = juce::jlimit (-18.0f, 18.0f, (float) (10.0 * std::log10 (ein / eout)));
            gainDb = target + (gainDb - target) * gainA;
            amountSm = amount + (amountSm - amount) * amountA;          // marche/arret sans a-coup

            const float g = dbToGain (gainDb * amountSm);
            const float step = (g - lastGain) / (float) len;
            for (int i = start; i < start + len; ++i)
            {
                lastGain += step;
                L[i] *= lastGain;
                R[i] *= lastGain;
            }
            lastGain = g;
        }
        currentDb.store (gainDb * amountSm, std::memory_order_relaxed);
    }

    std::atomic<float> currentDb { 0.0f };

private:
    struct Weighting { Biquad hp, sh; double energy = 0.0; };

    void measure (Weighting& w, const juce::AudioBuffer<float>& b, int n)
    {
        const auto* L = b.getReadPointer (0);
        const auto* R = b.getReadPointer (1);
        double e = w.energy;
        const double a = emaA;
        for (int i = 0; i < n; ++i)
        {
            const double l = w.sh.process (w.hp.process (L[i], 0), 0);
            const double r = w.sh.process (w.hp.process (R[i], 1), 1);
            e = a * e + (1.0 - a) * 0.5 * (l * l + r * r);
        }
        w.energy = e;
    }

    static constexpr int chunk = 32;
    Weighting wIn, wOut;
    double fs = 44100.0;
    float emaA = 0.9999f, gainA = 0.99f;
    float gainDb = 0.0f, lastGain = 1.0f, amountSm = 0.0f, amountA = 0.9f;
};

//==============================================================================
// Etage analogique de sortie, traite a 8x la frequence d'echantillonnage.
// Trois caracteres de bus, chacun a gain unite aux faibles niveaux (la couleur monte avec DRIVE
// sans changer le volume) :
//   CLASS A : transformateur et etage classe A. Les graves saturent les premiers (noyau de fer),
//             harmoniques paires douces, bande passante limitee vers 60 kHz.
//   VCA     : bus de console a VCA, net et serre, harmoniques impaires discretes.
//   TAPE    : bosse de tete dans le grave, compression magnetique arrondie, aigu adouci.
// Les deux voies ont de legeres tolerances de composants differentes, comme du vrai materiel,
// et une diaphonie a -60 dB : l'image respire sans bouger.
class AnalogStage
{
public:
    void prepare (double osRate)
    {
        fs = osRate;
        for (int ch = 0; ch < 2; ++ch)
        {
            const double tol = ch == 0 ? 1.0 : 1.03;           // ~3 % d'ecart entre les voies
            ironLf[ch].setCutoff (70.0 * tol, fs);
            hfClassA[ch].setCutoff (62000.0 / tol, fs);
            hfVca[ch].setCutoff (90000.0 / tol, fs);
            hfTape[ch].setCutoff (26000.0 / tol, fs);
            biasCh[ch] = ch == 0 ? 0.0f : 0.012f;
        }
        bump.k = BiquadCoeffs::peak (fs, 55.0, 0.9, 1.3);
        dip.k = BiquadCoeffs::peak (fs, 110.0, 1.2, -0.5);
        dcA = (float) std::exp (-2.0 * BiquadCoeffs::pi * 6.0 / fs);
        driveSm.reset (fs, 0.05);
        mixSm.reset (fs, 0.03);
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            ironLf[ch].reset(); hfClassA[ch].reset(); hfVca[ch].reset(); hfTape[ch].reset();
            dcX[ch] = dcY[ch] = 0.0f;
        }
        bump.reset(); dip.reset();
    }

    void setTargets (bool on, int model, float driveDb)
    {
        mdl = model;
        driveSm.setTargetValue (dbToGain (driveDb));
        mixSm.setTargetValue (on ? 1.0f : 0.0f);
    }

    void snap() { driveSm.setCurrentAndTargetValue (driveSm.getTargetValue()); mixSm.setCurrentAndTargetValue (mixSm.getTargetValue()); }

    bool isActive() const { return mixSm.getCurrentValue() > 0.0f || mixSm.isSmoothing(); }

    // traite une paire d'echantillons sur-echantillonnes
    inline void process (float& l, float& r) noexcept
    {
        const float g = driveSm.getNextValue();
        const float on = mixSm.getNextValue();
        if (on <= 0.0f) return;

        float yl = colour (l * g, 0) / g;
        float yr = colour (r * g, 1) / g;
        // diaphonie
        const float xl = yl + 0.001f * yr, xr = yr + 0.001f * yl;
        // bloqueur de continu (l'asymetrie cree un leger offset)
        float ol = dcBlock (xl, 0), orr = dcBlock (xr, 1);
        l += (ol - l) * on;
        r += (orr - r) * on;
    }

private:
    // courbes normalisees : pente 1 a l'origine, sortie nulle pour une entree nulle
    static inline float asymTanh (float x, float a) noexcept
    {
        const float ta = std::tanh (a);
        return (std::tanh (x + a) - ta) / (1.0f - ta * ta);
    }

    inline float colour (float x, int ch) noexcept
    {
        switch (mdl)
        {
            case 0: // CLASS A + transformateur
            {
                const float lf = ironLf[ch].lp (x, ch);
                const float core = std::tanh (1.3f * lf) / 1.3f;       // le fer sature d'abord dans le grave
                float y = (x - lf) + core;
                y = asymTanh (0.8f * y, 0.18f + biasCh[ch]) / 0.8f;    // classe A : harmoniques paires
                return hfClassA[ch].lp (y, ch);
            }
            case 1: // VCA de bus
            {
                const float u = x + 0.02f + biasCh[ch];
                const float f = [] (float v) { return v / std::pow (1.0f + std::pow (std::abs (v) * 0.7f, 2.5f), 0.4f); } (u)
                              - [] (float v) { return v / std::pow (1.0f + std::pow (std::abs (v) * 0.7f, 2.5f), 0.4f); } (0.02f + biasCh[ch]);
                return hfVca[ch].lp (f, ch);
            }
            default: // TAPE
            {
                float y = ch == 0 ? dip.process (bump.process (x, 0), 0) : dip.process (bump.process (x, 1), 1);
                y = asymTanh (0.9f * y, 0.05f + biasCh[ch]) / 0.9f;
                y = y / std::sqrt (1.0f + 0.08f * y * y);               // compression magnetique douce
                return hfTape[ch].lp (y, ch);
            }
        }
    }

    inline float dcBlock (float x, int ch) noexcept
    {
        const float y = x - dcX[ch] + dcA * dcY[ch];
        dcX[ch] = x; dcY[ch] = y;
        return y;
    }

    double fs = 176400.0;
    int mdl = 0;
    OnePole ironLf[2], hfClassA[2], hfVca[2], hfTape[2];
    Biquad bump, dip;
    float biasCh[2] {};
    float dcX[2] {}, dcY[2] {}, dcA = 0.9999f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveSm { 1.0f };
    juce::SmoothedValue<float> mixSm;
};

//==============================================================================
// Section de sortie, entierement sur-echantillonnee x8 (phase lineaire) :
// etage analogique -> gain de sortie -> ecreteur doux. A 8x, l ecretage ne replie rien dans
// l'audible et les crêtes inter-echantillons sont tenues bien mieux qu'a la frequence de base.
class OutputStage
{
public:
    OutputStage() { setupOversampler (os, 0.22f); }

    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        os.initProcessing ((size_t) maxBlock);
        os.reset();
        analog.prepare (fs * osFactor);
        outSm.reset (fs * osFactor, 0.05);
        ceilSm.reset (fs * osFactor, 0.05);
        clipSm.reset (fs * osFactor, 0.02);
    }

    float latency() const { return os.getLatencyInSamples(); }

    void setTargets (bool analogOn, int model, float analogDriveDb, float outGainDb, bool clipOn, float ceilingDb, bool snap = false)
    {
        analog.setTargets (analogOn, model, analogDriveDb);
        outSm.setTargetValue (dbToGain (outGainDb));
        ceilSm.setTargetValue (dbToGain (ceilingDb));
        clipSm.setTargetValue (clipOn ? 1.0f : 0.0f);
        if (snap)
        {
            analog.snap();
            outSm.setCurrentAndTargetValue (outSm.getTargetValue());
            ceilSm.setCurrentAndTargetValue (ceilSm.getTargetValue());
            clipSm.setCurrentAndTargetValue (clipSm.getTargetValue());
        }
    }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = os.processSamplesUp (block);
        auto* L = up.getChannelPointer (0);
        auto* R = up.getChannelPointer (1);
        const int N = (int) up.getNumSamples();

        for (int i = 0; i < N; ++i)
        {
            float l = L[i], r = R[i];
            analog.process (l, r);
            const float g = outSm.getNextValue();
            l *= g; r *= g;

            const float c = ceilSm.getNextValue();
            const float cl = clipSm.getNextValue();
            if (cl > 0.0f)
            {
                const float k = 0.75f * c;
                auto soft = [c, k] (float x)
                {
                    const float a = std::abs (x);
                    if (a <= k) return x;
                    const float y = k + (c - k) * std::tanh ((a - k) / (c - k));
                    return x < 0.0f ? -y : y;
                };
                l += (soft (l) - l) * cl;
                r += (soft (r) - r) * cl;
            }
            L[i] = l; R[i] = r;
        }
        os.processSamplesDown (block);
    }

private:
    juce::dsp::Oversampling<float> os { 2 };
    AnalogStage analog;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outSm { 1.0f }, ceilSm { 1.0f };
    juce::SmoothedValue<float> clipSm;
    double fs = 44100.0;
};
