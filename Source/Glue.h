#pragma once

#include "Racks.h"

// Rack 6 : GLUE. Un nuage de grains preleve sur le signal nourrit une reverberation
// a reseau de retards (FDN 8 lignes). La reverb s'efface sous le mix (DUCK) pour coller sans brouiller.
class GlueRack
{
public:
    explicit GlueRack (juce::AudioProcessorValueTreeState& s)
    {
        blend.bind (s, "glue_blend"); grain.bind (s, "glue_grain"); density.bind (s, "glue_density");
        spray.bind (s, "glue_spray"); pitch.bind (s, "glue_pitch"); size.bind (s, "glue_size");
        decay.bind (s, "glue_decay"); damp.bind (s, "glue_damp"); duck.bind (s, "glue_duck");
        freeze.bind (s, "glue_freeze");
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        hist.setSize (2, (int) (fs * 3.0) + 4, false, true, true);
        for (int i = 0; i < numLines; ++i)
            lines[i].assign ((size_t) (maxLineSeconds * fs) + 4, 0.0f);
        preL.assign ((size_t) (0.05 * fs) + 4, 0.0f);
        preR.assign ((size_t) (0.05 * fs) + 4, 0.0f);
        blendSm.reset (fs, 0.08); blendSm.setCurrentAndTargetValue (blend.get());
        reset();
    }

    void reset()
    {
        hist.clear();
        writePos = 0;
        for (auto& g : grains) g.active = false;
        nextGrain = 0.0;
        for (int i = 0; i < numLines; ++i)
        {
            std::fill (lines[i].begin(), lines[i].end(), 0.0f);
            linePos[i] = 0;
            lp[i] = 0.0f;
        }
        std::fill (preL.begin(), preL.end(), 0.0f);
        std::fill (preR.begin(), preR.end(), 0.0f);
        prePos = 0;
        env = 0.0f;
        lfo = 0.0;
        hpIn[0] = hpIn[1] = 0.0f;
    }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        blendSm.setTargetValue (blend.get());
        const int grainLen = std::max (32, (int) (grain.get() * 0.001f * (float) fs));
        const float dens = density.get();
        const float spr = spray.get();
        const float ratio = std::pow (2.0f, Params::gluePitchSemis (pitch.choice()) / 12.0f);
        const float sz = size.get();
        const float t60 = decay.get();
        const float dmp = damp.get();
        const float dk = duck.get();
        const bool frozen = freeze.on();
        const int histLen = hist.getNumSamples();

        // longueurs des lignes (nombres premiers etales), mises a l'echelle par SIZE
        static const float baseMs[numLines] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
        int len[numLines];
        float fb[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            const float ms = baseMs[i] * (0.35f + 1.65f * sz);
            len[i] = juce::jlimit (16, (int) lines[i].size() - 4, (int) (ms * 0.001f * (float) fs));
            fb[i] = std::pow (10.0f, -3.0f * (float) len[i] / (t60 * (float) fs));
        }
        const float dampA = 0.05f + 0.85f * dmp;                   // amorti des aigus dans la boucle
        const float grainsPerSample = (2.0f + dens * dens * 70.0f) / (float) fs;
        const float grainGain = dens > 0.0f ? 0.9f / std::sqrt (1.0f + dens * 10.0f) : 0.0f;
        const float feedIn = 1.0f - 0.6f * dens;
        const float envAtk = (float) std::exp (-1.0 / (0.005 * fs));
        const float envRel = (float) std::exp (-1.0 / (0.25 * fs));
        const int preLen = (int) (0.018 * fs);
        const float hpA = (float) std::exp (-2.0 * BiquadCoeffs::pi * 120.0 / fs);

        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        auto* hL = hist.getWritePointer (0);
        auto* hR = hist.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            if (! frozen)
            {
                hL[writePos] = inL;
                hR[writePos] = inR;
            }

            // --- ordonnanceur de grains
            nextGrain -= 1.0;
            if (dens > 0.0f && nextGrain <= 0.0)
            {
                startGrain (grainLen, spr, ratio, histLen, frozen);
                const float jitter = 1.0f + (rng.nextFloat() - 0.5f) * 1.2f * spr;
                nextGrain += std::max (1.0, (double) (jitter / grainsPerSample));
            }

            float gL = 0.0f, gR = 0.0f;
            for (auto& g : grains)
            {
                if (! g.active) continue;
                const float ph = (float) g.age / (float) g.length;
                const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * ph);
                double rp = g.pos;
                while (rp >= histLen) rp -= histLen;
                while (rp < 0) rp += histLen;
                const int i0 = (int) rp, i1 = (i0 + 1) % histLen;
                const float fr = (float) (rp - i0);
                const float sL = hL[i0] + fr * (hL[i1] - hL[i0]);
                const float sR = hR[i0] + fr * (hR[i1] - hR[i0]);
                gL += sL * w * g.panL;
                gR += sR * w * g.panR;
                g.pos += g.rate;
                if (++g.age >= g.length) g.active = false;
            }
            gL *= grainGain;
            gR *= grainGain;

            // --- entree de la reverb : signal (passe-haut) + grains, apres pre-delai
            float xL = inL * feedIn + gL;
            float xR = inR * feedIn + gR;
            hpIn[0] = xL + hpA * (hpIn[0] - xL);
            hpIn[1] = xR + hpA * (hpIn[1] - xR);
            xL -= hpIn[0];
            xR -= hpIn[1];

            preL[(size_t) prePos] = xL;
            preR[(size_t) prePos] = xR;
            int rpPre = prePos - preLen;
            if (rpPre < 0) rpPre += (int) preL.size();
            xL = preL[(size_t) rpPre];
            xR = preR[(size_t) rpPre];
            if (++prePos >= (int) preL.size()) prePos = 0;

            // --- FDN 8 lignes, matrice de Hadamard, legere modulation
            lfo += 0.35 / fs;
            if (lfo > 1.0) lfo -= 1.0;
            float o[numLines];
            for (int k = 0; k < numLines; ++k)
            {
                const auto& line = lines[k];
                const int sz2 = (int) line.size();
                const float mod = (k & 1) ? (float) std::sin (2.0 * BiquadCoeffs::pi * (lfo + k * 0.125)) * 6.0f : 0.0f;
                double rd = (double) linePos[k] - len[k] - mod;
                while (rd < 0) rd += sz2;
                const int r0 = (int) rd % sz2, r1 = (r0 + 1) % sz2;
                const float fr = (float) (rd - std::floor (rd));
                float v = line[(size_t) r0] + fr * (line[(size_t) r1] - line[(size_t) r0]);
                lp[k] = v + dampA * (lp[k] - v);
                o[k] = lp[k] * fb[k];
            }
            float h[numLines];
            hadamard8 (o, h);

            for (int k = 0; k < numLines; ++k)
            {
                const float inj = (k & 1) ? xR : xL;
                lines[k][(size_t) linePos[k]] = h[k] + inj * 0.35f;
                if (++linePos[k] >= (int) lines[k].size()) linePos[k] = 0;
            }

            float wL = (o[0] + o[2] + o[4] + o[6]) * 0.5f;
            float wR = (o[1] + o[3] + o[5] + o[7]) * 0.5f;

            // --- ducking : la reverb s'efface quand le mix joue
            const float lvl = std::max (std::abs (inL), std::abs (inR));
            env = lvl > env ? envAtk * env + (1.0f - envAtk) * lvl : envRel * env + (1.0f - envRel) * lvl;
            const float norm = juce::jlimit (0.0f, 1.0f, (gainToDb (env) + 36.0f) / 30.0f);
            const float dg = 1.0f - dk * 0.85f * norm;

            const float bl = blendSm.getNextValue();
            wL *= dg * bl;
            wR *= dg * bl;
            L[i] = inL * (1.0f - 0.35f * bl) + wL;
            R[i] = inR * (1.0f - 0.35f * bl) + wR;

            if (! frozen && ++writePos >= histLen) writePos = 0;
        }
        activeGrains.store ((float) countActive(), std::memory_order_relaxed);
    }

    std::atomic<float> activeGrains { 0.0f };

private:
    static constexpr int numLines = 8;
    static constexpr int maxGrains = 48;
    static constexpr float maxLineSeconds = 0.16f;

    struct Grain { bool active = false; double pos = 0, rate = 1; int age = 0, length = 1; float panL = 1, panR = 1; };

    static void hadamard8 (const float* x, float* y) noexcept
    {
        float a[8];
        for (int i = 0; i < 8; ++i) a[i] = x[i];
        for (int h = 1; h < 8; h <<= 1)
            for (int i = 0; i < 8; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float u = a[j], v = a[j + h];
                    a[j] = u + v; a[j + h] = u - v;
                }
        const float s = 0.35355339f; // 1/sqrt(8)
        for (int i = 0; i < 8; ++i) y[i] = a[i] * s;
    }

    void startGrain (int length, float spr, float ratio, int histLen, bool frozen)
    {
        for (auto& g : grains)
        {
            if (g.active) continue;
            const float detune = std::pow (2.0f, (rng.nextFloat() - 0.5f) * spr * 0.4f / 12.0f);
            g.rate = ratio * detune;
            // le grain doit lire du passe : on recule assez pour ne pas depasser la tete d'ecriture
            const double needed = (g.rate > 1.0 ? (g.rate - 1.0) * length : 0.0) + 64.0;
            const double back = needed + (double) rng.nextFloat() * spr * 0.6 * fs + (frozen ? 0.0 : 0.0);
            g.pos = (double) writePos - juce::jmin (back, (double) histLen * 0.8);
            if (g.pos < 0) g.pos += histLen;
            g.age = 0;
            g.length = length;
            const float pan = 0.5f + (rng.nextFloat() - 0.5f) * spr;
            g.panL = std::sqrt (1.0f - pan) * 1.414f;
            g.panR = std::sqrt (pan) * 1.414f;
            g.active = true;
            return;
        }
    }

    int countActive() const { int c = 0; for (auto& g : grains) c += g.active ? 1 : 0; return c; }

    P blend, grain, density, spray, pitch, size, decay, damp, duck, freeze;
    juce::AudioBuffer<float> hist;
    juce::SmoothedValue<float> blendSm;
    Grain grains[maxGrains];
    std::vector<float> lines[numLines];
    int linePos[numLines] {};
    float lp[numLines] {};
    std::vector<float> preL, preR;
    int prePos = 0;
    int writePos = 0;
    double nextGrain = 0.0;
    double lfo = 0.0;
    float env = 0.0f;
    float hpIn[2] {};
    juce::Random rng { 0x6155 };
    double fs = 44100.0;
};
