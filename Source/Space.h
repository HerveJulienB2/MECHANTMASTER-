#pragma once

#include "Racks.h"

// Rack 7 : SPACE. Traitement milieu/cotes : basses en mono sous une frequence (filtre du 4e ordre
// sur le canal S, le milieu n'est jamais touche), largeur, air sur les cotes, profondeur
// (decorrelation du milieu injectee dans les cotes), balance et ecoute mono.
class SpaceRack
{
public:
    explicit SpaceRack (juce::AudioProcessorValueTreeState& s)
    {
        monoBass.bind (s, "space_monobass"); monoFreq.bind (s, "space_monofreq"); width.bind (s, "space_width");
        sideAir.bind (s, "space_sideair"); airFreq.bind (s, "space_airfreq"); depth.bind (s, "space_depth");
        balance.bind (s, "space_balance"); monoCheck.bind (s, "space_monocheck");
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        widthSm.reset (fs, 0.05);   widthSm.setCurrentAndTargetValue (width.get());
        balSm.reset (fs, 0.05);     balSm.setCurrentAndTargetValue (balance.get());
        depthSm.reset (fs, 0.05);   depthSm.setCurrentAndTargetValue (depth.get());
        reset();
    }

    void reset()
    {
        lp1.reset(); lp2.reset(); air.reset(); depthHp.reset();
        for (auto& a : ap) a = 0.0f;
        for (auto& a : apIn) a = 0.0f;
        sLL = sRR = sLR = 0.0;
    }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        const bool mb = monoBass.on();
        // passe-haut Linkwitz-Riley du 4e ordre sur S : tout ce qui est sous la frequence devient mono
        lp1.k = BiquadCoeffs::highPass (fs, monoFreq.get(), 0.7071);
        lp2.k = lp1.k;
        air.k = BiquadCoeffs::highShelf (fs, airFreq.get(), sideAir.get(), 0.7);
        const bool useAir = std::abs (sideAir.get()) > 0.05f;
        depthHp.setCutoff (300.0, fs);
        widthSm.setTargetValue (width.get());
        balSm.setTargetValue (balance.get());
        depthSm.setTargetValue (depth.get());
        const bool mono = monoCheck.on();

        // coefficients des passe-tout de decorrelation
        static const float apc[4] = { 0.62f, -0.41f, 0.53f, -0.27f };

        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        double ll = 0, rr = 0, lr = 0;

        for (int i = 0; i < n; ++i)
        {
            float m = 0.5f * (L[i] + R[i]);
            float s = 0.5f * (L[i] - R[i]);

            if (mb)
            {
                s = lp2.process (lp1.process (s, 0), 0);
            }
            if (useAir) s = air.process (s, 0);

            const float dp = depthSm.getNextValue();
            if (dp > 0.0005f)
            {
                float x = m - depthHp.lp (m, 0);
                for (int k = 0; k < 4; ++k)
                {
                    const float y = -apc[k] * x + apIn[k] + apc[k] * ap[k];
                    apIn[k] = x; ap[k] = y; x = y;
                }
                s += x * dp * 0.6f;
            }

            s *= widthSm.getNextValue();

            float l = m + s, r = m - s;
            const float b = balSm.getNextValue();
            l *= std::min (1.0f, 1.0f - b);
            r *= std::min (1.0f, 1.0f + b);
            if (mono) { const float mm = 0.5f * (l + r); l = r = mm; }

            L[i] = l; R[i] = r;
            ll += (double) l * l; rr += (double) r * r; lr += (double) l * r;
        }

        // correlation lissee (environ 300 ms)
        const double k = std::exp (-(double) n / (0.3 * fs));
        sLL = sLL * k + ll; sRR = sRR * k + rr; sLR = sLR * k + lr;
        const double den = std::sqrt (sLL * sRR);
        correlation.store (den > 1e-9 ? (float) (sLR / den) : 1.0f, std::memory_order_relaxed);
    }

    std::atomic<float> correlation { 1.0f };

private:
    P monoBass, monoFreq, width, sideAir, airFreq, depth, balance, monoCheck;
    Biquad lp1, lp2, air;
    OnePole depthHp;
    float ap[4] {}, apIn[4] {};
    juce::SmoothedValue<float> widthSm, balSm, depthSm;
    double sLL = 0, sRR = 0, sLR = 0;
    double fs = 44100.0;
};
