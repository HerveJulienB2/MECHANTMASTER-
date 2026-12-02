#pragma once

#include <atomic>
#include <cmath>
#include <array>
#include <algorithm>
#include "Biquad.h"

// Mesure de sonie selon l'ITU-R BS.1770-4 / EBU R128 :
// ponderation K, momentane (400 ms), court terme (3 s), integre (portes -70 LUFS et -10 LU),
// LRA (EBU Tech 3342) et true peak (sur-echantillonnage x4).
// Les histogrammes evitent toute allocation : la mesure integree peut durer indefiniment.
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // ponderation K : etage "head" (plateau aigu) puis passe-haut RLB
        shelf.k = kShelf (fs);
        rlb.k = BiquadCoeffs::highPass (fs, 38.13547087602444, 0.5003270373238773);
        blockSize = std::max (1, (int) std::lround (fs * 0.1));
        reset();
    }

    void reset()
    {
        shelf.reset(); rlb.reset();
        acc = 0.0; accCount = 0;
        blocks.fill (0.0); blockIdx = 0; blocksSeen = 0;
        histI.fill (0); histIEnergy.fill (0.0);
        histS.fill (0);
        for (auto& h : tpHist) h.fill (0.0f);
        tpPos = 0;
        momentary.store (-100.0f); shortTerm.store (-100.0f); integrated.store (-100.0f);
        lra.store (0.0f); truePeakDb.store (-100.0f);
        tpMax = 0.0f;
        shortSeries.fill (-100.0f);
        seriesPos.store (0);
        stCounter = 0;
    }

    void process (const float* L, const float* R, int n)
    {
        if (resetRequested.exchange (false)) reset();

        for (int i = 0; i < n; ++i)
        {
            const float l = rlb.process (shelf.process (L[i], 0), 0);
            const float r = rlb.process (shelf.process (R[i], 1), 1);
            acc += (double) l * l + (double) r * r;
            truePeak (L[i], R[i]);

            if (++accCount >= blockSize)
            {
                blocks[(size_t) blockIdx] = acc / accCount;
                blockIdx = (blockIdx + 1) % (int) blocks.size();
                ++blocksSeen;
                acc = 0.0; accCount = 0;
                onBlock();
            }
        }
        truePeakDb.store (20.0f * std::log10 (std::max (tpMax, 1.0e-6f)), std::memory_order_relaxed);
    }

    void requestReset() noexcept { resetRequested.store (true); }

    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f },
                       lra { 0.0f }, truePeakDb { -100.0f };

    // historique du court terme pour l'affichage : une valeur toutes les 0,5 s, 120 valeurs (60 s)
    static constexpr int seriesLen = 120;
    std::array<float, seriesLen> shortSeries {};
    std::atomic<int> seriesPos { 0 };

private:
    static BiquadCoeffs kShelf (double fs)
    {
        // formule de pyloudnorm / libebur128 pour l'etage de pre-filtre a toute frequence
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (BiquadCoeffs::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        BiquadCoeffs c;
        c.b0 = (Vh + Vb * K / Q + K * K) / a0;
        c.b1 = 2.0 * (K * K - Vh) / a0;
        c.b2 = (Vh - Vb * K / Q + K * K) / a0;
        c.a1 = 2.0 * (K * K - 1.0) / a0;
        c.a2 = (1.0 - K / Q + K * K) / a0;
        return c;
    }

    static float lufsOf (double meanSquare) { return (float) (-0.691 + 10.0 * std::log10 (std::max (meanSquare, 1.0e-12))); }

    double windowMean (int numBlocks) const
    {
        double s = 0.0;
        const int count = std::min (numBlocks, (int) std::min<long long> (blocksSeen, (long long) blocks.size()));
        if (count == 0) return 0.0;
        for (int k = 1; k <= count; ++k)
            s += blocks[(size_t) ((blockIdx - k + (int) blocks.size()) % (int) blocks.size())];
        return s / numBlocks;
    }

    static int binOf (float lufs) { return std::clamp ((int) std::floor ((lufs + 70.0f) * 10.0f), 0, numBins - 1); }
    static float lufsOfBin (int b) { return -70.0f + (b + 0.5f) * 0.1f; }

    void onBlock()
    {
        // momentane : 4 blocs de 100 ms (fenetres de 400 ms avec 75 % de recouvrement)
        const double m = windowMean (4);
        const float mL = lufsOf (m);
        momentary.store (blocksSeen >= 4 ? mL : -100.0f, std::memory_order_relaxed);

        if (blocksSeen >= 4 && mL > -70.0f)
        {
            const int b = binOf (mL);
            ++histI[(size_t) b];
            histIEnergy[(size_t) b] += m;
            updateIntegrated();
        }

        // court terme : 30 blocs (3 s)
        const double s = windowMean (30);
        const float sL = lufsOf (s);
        if (blocksSeen >= 30)
        {
            shortTerm.store (sL, std::memory_order_relaxed);
            if (sL > -70.0f) { ++histS[(size_t) binOf (sL)]; updateLra(); }
        }
        else shortTerm.store (-100.0f, std::memory_order_relaxed);

        if (++stCounter >= 5)
        {
            stCounter = 0;
            const int p = seriesPos.load (std::memory_order_relaxed);
            shortSeries[(size_t) p] = blocksSeen >= 30 ? sL : -100.0f;
            seriesPos.store ((p + 1) % seriesLen, std::memory_order_release);
        }
    }

    void updateIntegrated()
    {
        double e = 0.0; long long c = 0;
        for (int b = 0; b < numBins; ++b) { e += histIEnergy[(size_t) b]; c += histI[(size_t) b]; }
        if (c == 0) return;
        const float relGate = lufsOf (e / (double) c) - 10.0f;
        double e2 = 0.0; long long c2 = 0;
        for (int b = binOf (relGate) + 1; b < numBins; ++b) { e2 += histIEnergy[(size_t) b]; c2 += histI[(size_t) b]; }
        if (c2 > 0) integrated.store (lufsOf (e2 / (double) c2), std::memory_order_relaxed);
    }

    void updateLra()
    {
        // porte relative -20 LU sur les valeurs court terme, puis percentiles 10 et 95
        double e = 0.0; long long c = 0;
        for (int b = 0; b < numBins; ++b)
            if (histS[(size_t) b] > 0) { e += histS[(size_t) b] * std::pow (10.0, (lufsOfBin (b) + 0.691) / 10.0); c += histS[(size_t) b]; }
        if (c == 0) return;
        const float gate = lufsOf (e / (double) c) - 20.0f;
        long long total = 0;
        const int first = binOf (gate) + 1;
        for (int b = first; b < numBins; ++b) total += histS[(size_t) b];
        if (total < 2) return;
        long long run = 0; float lo = 0.0f, hi = 0.0f; bool gotLo = false;
        for (int b = first; b < numBins; ++b)
        {
            run += histS[(size_t) b];
            if (! gotLo && run >= (long long) (0.10 * (double) total)) { lo = lufsOfBin (b); gotLo = true; }
            if (run >= (long long) (0.95 * (double) total)) { hi = lufsOfBin (b); break; }
        }
        lra.store (std::max (0.0f, hi - lo), std::memory_order_relaxed);
    }

    // true peak : interpolation x4 par un filtre polyphase (sinc fenetre, 12 coefficients par phase)
    void truePeak (float l, float r)
    {
        tpHist[0][(size_t) tpPos] = l;
        tpHist[1][(size_t) tpPos] = r;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int ph = 0; ph < 4; ++ph)
            {
                float y = 0.0f;
                for (int t = 0; t < tpTaps; ++t)
                    y += tpHist[(size_t) ch][(size_t) ((tpPos - t + tpTaps) % tpTaps)] * coeffs()[(size_t) ph][(size_t) t];
                tpMax = std::max (tpMax, std::abs (y));
            }
        }
        tpPos = (tpPos + 1) % tpTaps;
    }

    static constexpr int tpTaps = 12;
    static const std::array<std::array<float, tpTaps>, 4>& coeffs()
    {
        static const auto c = []
        {
            std::array<std::array<float, tpTaps>, 4> k {};
            for (int ph = 0; ph < 4; ++ph)
                for (int t = 0; t < tpTaps; ++t)
                {
                    const double x = (double) t - (tpTaps / 2 - 1) - ph / 4.0 - 0.0;
                    const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (BiquadCoeffs::pi * x) / (BiquadCoeffs::pi * x);
                    const double w = 0.5 + 0.5 * std::cos (BiquadCoeffs::pi * x / (tpTaps / 2.0 + 0.5));
                    k[(size_t) ph][(size_t) t] = (float) (sinc * w);
                }
            return k;
        }();
        return c;
    }

    static constexpr int numBins = 800; // -70 .. +10 LUFS par pas de 0,1 LU

    double fs = 48000.0;
    Biquad shelf, rlb;
    double acc = 0.0;
    int accCount = 0, blockSize = 4800;
    std::array<double, 32> blocks {};
    int blockIdx = 0;
    long long blocksSeen = 0;
    std::array<long long, numBins> histI {};
    std::array<double, numBins> histIEnergy {};
    std::array<long long, numBins> histS {};
    std::array<std::array<float, tpTaps>, 2> tpHist {};
    int tpPos = 0;
    float tpMax = 0.0f;
    int stCounter = 0;
    std::atomic<bool> resetRequested { false };
};
