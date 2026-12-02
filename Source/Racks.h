#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>
#include "Parameters.h"
#include "Biquad.h"

// Moteurs audio des cinq racks. Chaque rack traite le tampon stereo en place.

// Informations de tempo partagees par les racks synchronises.
struct TransportInfo
{
    double ppqAtBlockStart = 0.0;   // position en noires au debut du bloc
    double samplesPerBeat  = 22050.0;
    double bpm             = 120.0;
};

// Sur-echantillonnage x8 a phase lineaire (trois etages FIR demi-bande equiripple).
// Bande passante plate jusqu'a 0,45 fs (19,8 kHz a 44,1 kHz), rejection 90 dB : les non-linearites
// ne replient rien d'audible et l'aigu n'est pas colore.
// Chaque sur-echantillonneur a une latence fractionnaire ; le plugin en enchaine toujours deux
// (saturation et sortie) dont les fractions se completent : la latence totale est entiere. On n'utilise
// surtout pas la latence "entiere" de JUCE, qui ajoute un passe-tout (phase non lineaire dans l'aigu).
// w3 regle la largeur de transition du dernier etage : la saturation (0,20 -> 72,75 ech.) et la
// sortie (0,22 -> 72,25 ech.) totalisent exactement 145 echantillons.
inline void setupOversampler (juce::dsp::Oversampling<float>& os, float w3)
{
    using OS = juce::dsp::Oversampling<float>;
    os.addOversamplingStage (OS::filterHalfBandFIREquiripple, 0.05f, -90.0f, 0.05f, -90.0f);
    os.addOversamplingStage (OS::filterHalfBandFIREquiripple, 0.12f, -80.0f, 0.12f, -80.0f);
    os.addOversamplingStage (OS::filterHalfBandFIREquiripple, w3, -75.0f, w3, -75.0f);
    os.setUsingIntegerLatency (false);
}
constexpr int osFactor = 8;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-6f)); }

// Lecture d'un parametre (valeur reelle, pas normalisee).
struct P
{
    std::atomic<float>* v = nullptr;
    void bind (juce::AudioProcessorValueTreeState& s, const juce::String& id)
    {
        v = s.getRawParameterValue (id);
        jassert (v != nullptr);
    }
    float get() const noexcept     { return v->load (std::memory_order_relaxed); }
    int   choice() const noexcept  { return (int) std::lround (get()); }
    bool  on() const noexcept      { return get() > 0.5f; }
};

//==============================================================================
// Rack 1 : EQ de console (passe-haut, grave, bas-medium, haut-medium, air)
class EqRack
{
public:
    explicit EqRack (juce::AudioProcessorValueTreeState& s)
    {
        hpf.bind (s, "eq_hpf");
        lowF.bind (s, "eq_low_f");  lowG.bind (s, "eq_low_g");
        lmF.bind (s, "eq_lm_f");    lmG.bind (s, "eq_lm_g");   lmQ.bind (s, "eq_lm_q");
        hmF.bind (s, "eq_hm_f");    hmG.bind (s, "eq_hm_g");   hmQ.bind (s, "eq_hm_q");
        airF.bind (s, "eq_air_f");  airG.bind (s, "eq_air_g");
    }

    void prepare (double sampleRate) { fs = sampleRate; first = true; for (auto& b : bands) b.reset(); }
    void reset() { for (auto& b : bands) b.reset(); }

    // Calcule les coefficients des 6 filtres pour des valeurs donnees (partage avec l'affichage).
    struct Settings { float hpf, lowF, lowG, lmF, lmG, lmQ, hmF, hmG, hmQ, airF, airG; };

    static void design (const Settings& s, double fs, BiquadCoeffs out[6])
    {
        using Pr = BiquadCoeffs::Proto;
        // passe-haut du 4e ordre (Butterworth : deux cellules Q 0.54 et 1.31)
        out[0] = BiquadCoeffs::highPass (fs, s.hpf, 0.5412);
        out[1] = BiquadCoeffs::highPass (fs, s.hpf, 1.3066);
        // shelves et cloches apparies au prototype analogique (pas de tassement pres de Nyquist)
        out[2] = BiquadCoeffs::matched (Pr::lowShelf,  fs, s.lowF, s.lowG, BiquadCoeffs::shelfQ (s.lowG, 0.6));
        out[3] = BiquadCoeffs::matched (Pr::peak,      fs, s.lmF, s.lmG, s.lmQ);
        out[4] = BiquadCoeffs::matched (Pr::peak,      fs, s.hmF, s.hmG, s.hmQ);
        out[5] = BiquadCoeffs::matched (Pr::highShelf, fs, s.airF, s.airG, BiquadCoeffs::shelfQ (s.airG, 0.6));
    }

    Settings readSettings() const
    {
        return { hpf.get(), lowF.get(), lowG.get(), lmF.get(), lmG.get(), lmQ.get(),
                 hmF.get(), hmG.get(), hmQ.get(), airF.get(), airG.get() };
    }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        // Les reglages glissent vers leur cible et les coefficients sont recalcules toutes les
        // 16 echantillons pendant le mouvement : aucun "zipper", aucun saut de filtre.
        const auto target = readSettings();
        if (first) { cur = target; first = false; redesign(); }

        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        constexpr int sub = 16;
        const float k = (float) std::exp (-(double) sub / (0.025 * fs));

        for (int start = 0; start < n; start += sub)
        {
            const int len = std::min (sub, n - start);
            if (glide (target, k)) redesign();

            for (int b = 0; b < 6; ++b)
            {
                if (b < 2 && ! hpfActive) continue;
                auto& f = bands[b];
                for (int i = start; i < start + len; ++i)
                {
                    L[i] = f.process (L[i], 0);
                    R[i] = f.process (R[i], 1);
                }
            }
        }
    }

private:
    // rapproche les reglages courants de la cible ; renvoie vrai si quelque chose a bouge
    bool glide (const Settings& target, float k)
    {
        float* c = &cur.hpf;
        const float* t = &target.hpf;
        bool moved = false;
        for (int i = 0; i < 11; ++i)
        {
            if (juce::exactlyEqual (c[i], t[i])) continue;
            const bool logScale = (i == 0 || i == 1 || i == 3 || i == 5 || i == 6 || i == 8 || i == 9);
            float v = logScale ? std::exp (std::log (t[i]) + (std::log (c[i]) - std::log (t[i])) * k)
                               : t[i] + (c[i] - t[i]) * k;
            if (std::abs (v - t[i]) <= 1.0e-4f * std::max (1.0f, std::abs (t[i]))) v = t[i];
            c[i] = v;
            moved = true;
        }
        return moved;
    }

    void redesign()
    {
        BiquadCoeffs k[6];
        design (cur, fs, k);
        for (int b = 0; b < 6; ++b) bands[b].k = k[b];
        // le passe-haut ne s'eteint qu'en butee basse (10 Hz), quand il n'a plus d'effet audible
        const bool hp = cur.hpf > 10.05f;
        if (hp && ! hpfActive) { bands[0].reset(); bands[1].reset(); }
        hpfActive = hp;
    }

    P hpf, lowF, lowG, lmF, lmG, lmQ, hmF, hmG, hmQ, airF, airG;
    Biquad bands[6];
    Settings cur {};
    bool first = true, hpfActive = false;
    double fs = 44100.0;
};

//==============================================================================
// Rack 2 : compresseur de bus facon console (detection stereo liee, genou doux, relachement auto a deux temps)
class CompRack
{
public:
    explicit CompRack (juce::AudioProcessorValueTreeState& s)
    {
        thresh.bind (s, "comp_thresh"); ratio.bind (s, "comp_ratio"); attack.bind (s, "comp_attack");
        release.bind (s, "comp_release"); makeup.bind (s, "comp_makeup"); scHpf.bind (s, "comp_schpf");
        mix.bind (s, "comp_mix");
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        mkSm.reset (fs, 0.05);  mkSm.setCurrentAndTargetValue (dbToGain (makeup.get()));
        mixSm.reset (fs, 0.05); mixSm.setCurrentAndTargetValue (mix.get());
        reset();
    }
    void reset() { envFast = envSlow = 0.0f; sc.reset(); }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        const float thr = thresh.get();
        const float R = Params::compRatio (ratio.choice());
        const float slope = 1.0f / R - 1.0f;
        const float knee = 6.0f;
        const float atk = coef (Params::compAttackMs (attack.choice()) * 0.001f);
        const float relS = Params::compReleaseS (release.choice());
        const bool autoRel = relS < 0.0f;
        const float relFast = coef (autoRel ? 0.06f : relS);
        const float relSlow = coef (autoRel ? 1.4f : relS);
        mkSm.setTargetValue (dbToGain (makeup.get()));
        mixSm.setTargetValue (mix.get());
        sc.k = BiquadCoeffs::highPass (fs, scHpf.get(), 0.7071);
        const bool useHpf = scHpf.get() > 21.0f;

        auto* L = buf.getWritePointer (0);
        auto* Rr = buf.getWritePointer (1);
        float maxGr = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float dl = L[i], dr = Rr[i];
            if (useHpf) { dl = sc.process (dl, 0); dr = sc.process (dr, 1); }
            const float level = std::max (std::abs (dl), std::abs (dr));
            const float x = gainToDb (level);

            const float over = x - thr;
            float gr;
            if (2.0f * over < -knee)                gr = 0.0f;
            else if (2.0f * std::abs (over) <= knee) gr = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
            else                                    gr = slope * over;

            // gr est negatif (dB de reduction)
            envFast = gr < envFast ? atk * envFast + (1.0f - atk) * gr : relFast * envFast + (1.0f - relFast) * gr;
            envSlow = gr < envSlow ? atk * envSlow + (1.0f - atk) * gr : relSlow * envSlow + (1.0f - relSlow) * gr;
            const float env = autoRel ? 0.55f * envFast + 0.45f * envSlow : envFast;

            maxGr = std::min (maxGr, env);
            // gain lisse par le detecteur, rattrapage et melange lisses : pas de clic au reglage
            const float wet = mixSm.getNextValue();
            const float g = (1.0f - wet) + dbToGain (env) * mkSm.getNextValue() * wet;
            L[i]  *= g;
            Rr[i] *= g;
        }
        gainReduction.store (maxGr, std::memory_order_relaxed);
    }

    std::atomic<float> gainReduction { 0.0f };

private:
    float coef (float seconds) const { return (float) std::exp (-1.0 / (std::max (seconds, 1.0e-5f) * fs)); }

    P thresh, ratio, attack, release, makeup, scHpf, mix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> mkSm { 1.0f };
    juce::SmoothedValue<float> mixSm;
    Biquad sc;
    float envFast = 0.0f, envSlow = 0.0f;
    double fs = 44100.0;
};

//==============================================================================
// Rack 3 : sidechain / pompe. Source LFO synchronisee au tempo, entree sidechain externe, ou les deux.
class DuckRack
{
public:
    explicit DuckRack (juce::AudioProcessorValueTreeState& s)
    {
        source.bind (s, "duck_source"); rate.bind (s, "duck_rate"); depth.bind (s, "duck_depth");
        attack.bind (s, "duck_attack"); release.bind (s, "duck_release"); curve.bind (s, "duck_curve");
        thresh.bind (s, "duck_thresh"); lowOnly.bind (s, "duck_lowonly");
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        split.setCutoff (150.0, fs);
        reset();
    }

    void reset() { split.reset(); extEnv = 0.0f; smoothed = 1.0f; }

    // sc : tampon sidechain externe (peut etre nul)
    void process (juce::AudioBuffer<float>& buf, int n, const TransportInfo& t, const juce::AudioBuffer<float>* sc)
    {
        const int src = source.choice();
        const bool useLfo = src == 0 || src == 2;
        const bool useExt = (src == 1 || src == 2) && sc != nullptr && sc->getNumChannels() > 0;
        const double cycleBeats = Params::duckRateBeats (rate.choice());
        const float d = depth.get();
        const float attackSamples = std::max (1.0f, attack.get() * 0.001f * (float) fs);
        const float rel = juce::jlimit (0.05f, 1.0f, release.get());
        const float cv = curve.get();
        const float thr = thresh.get();
        const bool lows = lowOnly.on();
        const float extAtk = (float) std::exp (-1.0 / (0.0008 * fs));
        const float extRel = (float) std::exp (-1.0 / ((0.04 + rel * 0.4) * fs));
        const float smooth = (float) std::exp (-1.0 / (0.0007 * fs));

        const double cycleSamples = cycleBeats * t.samplesPerBeat;
        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        float minGain = 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float duck = 0.0f;

            if (useLfo && cycleSamples > 1.0)
            {
                const double ppq = t.ppqAtBlockStart + (double) i / t.samplesPerBeat;
                double phase = std::fmod (ppq, cycleBeats);
                if (phase < 0.0) phase += cycleBeats;
                const float tS = (float) (phase / cycleBeats * cycleSamples); // echantillons depuis le temps
                const float relSamples = (float) cycleSamples * rel;
                float a;
                if (tS < attackSamples) a = tS / attackSamples;               // plongee
                else
                {
                    const float r = juce::jlimit (0.0f, 1.0f, (tS - attackSamples) / std::max (1.0f, relSamples));
                    a = std::pow (1.0f - r, cv);                                 // remontee
                }
                duck = std::max (duck, a);
            }

            if (useExt)
            {
                float s = 0.0f;
                for (int c = 0; c < sc->getNumChannels(); ++c)
                    s = std::max (s, std::abs (sc->getSample (c, i)));
                extEnv = s > extEnv ? extAtk * extEnv + (1.0f - extAtk) * s : extRel * extEnv + (1.0f - extRel) * s;
                const float over = gainToDb (extEnv) - thr;
                duck = std::max (duck, juce::jlimit (0.0f, 1.0f, over / 12.0f));
            }

            const float target = 1.0f - d * duck;
            smoothed = smooth * smoothed + (1.0f - smooth) * target;
            minGain = std::min (minGain, smoothed);

            if (lows)
            {
                const float lo0 = split.lp (L[i], 0), lo1 = split.lp (R[i], 1);
                L[i] = (L[i] - lo0) + lo0 * smoothed;
                R[i] = (R[i] - lo1) + lo1 * smoothed;
            }
            else
            {
                L[i] *= smoothed;
                R[i] *= smoothed;
            }
        }
        currentGain.store (minGain, std::memory_order_relaxed);
    }

    std::atomic<float> currentGain { 1.0f };

private:
    P source, rate, depth, attack, release, curve, thresh, lowOnly;
    OnePole split;
    float extEnv = 0.0f, smoothed = 1.0f;
    double fs = 44100.0;
};

//==============================================================================
// Rack 4 : saturation / distorsion, sur-echantillonnee x8 a phase lineaire. Plusieurs couleurs, du transformateur au repliement.
class DriveRack
{
public:
    explicit DriveRack (juce::AudioProcessorValueTreeState& s)
    {
        setupOversampler (osWet, 0.20f);
        setupOversampler (osDry, 0.20f);
        mode.bind (s, "drive_mode"); amount.bind (s, "drive_amount"); tone.bind (s, "drive_tone");
        bias.bind (s, "drive_bias"); mix.bind (s, "drive_mix"); trim.bind (s, "drive_trim");
        lowCut.bind (s, "drive_lowcut"); hiCut.bind (s, "drive_hicut");
        thump.bind (s, "drive_thump"); punish.bind (s, "drive_punish");
        enabled.bind (s, "drive_on");
    }

    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        osWet.initProcessing ((size_t) maxBlock);
        osDry.initProcessing ((size_t) maxBlock);
        dry.setSize (2, maxBlock, false, true, true);
        driveSm.reset (fs * osFactor, 0.03);
        onSm.reset (fs, 0.03);
        wetSm.reset (fs, 0.05);  wetSm.setCurrentAndTargetValue (mix.get());
        trimSm.reset (fs, 0.05); trimSm.setCurrentAndTargetValue (dbToGain (trim.get()));
        onSm.setCurrentAndTargetValue (enabled.on() ? 1.0f : 0.0f);
        reset();
    }

    void reset()
    {
        osWet.reset(); osDry.reset();
        preLow.reset(); preHigh.reset(); postHi.reset(); thumpF.reset(); tapeLp.reset(); tilt.reset();
        dc[0] = dc[1] = 0.0f; dcIn[0] = dcIn[1] = 0.0f;
        crushHold[0] = crushHold[1] = 0.0f; crushCount = 0;
        driveSm.setCurrentAndTargetValue (dbToGain (amount.get()));
    }

    float latency() const { return osWet.getLatencyInSamples(); }

    void process (juce::AudioBuffer<float>& buf, int n)
    {
        const int m = mode.choice();
        const double osFs = fs * osFactor;
        const float driveDb = amount.get() + (punish.on() ? 20.0f : 0.0f);
        driveSm.setTargetValue (dbToGain (driveDb));
        const float b = bias.get();
        onSm.setTargetValue (enabled.on() ? 1.0f : 0.0f);
        wetSm.setTargetValue (mix.get());
        const float tl = tone.get();
        trimSm.setTargetValue (dbToGain (trim.get()));

        preHigh.k = BiquadCoeffs::highPass (osFs, lowCut.get(), 0.7071);
        postHi.k  = lowPassCoeffs (osFs, hiCut.get());
        thumpF.k  = BiquadCoeffs::peak (osFs, 90.0, 0.9, thump.on() ? 6.0 : 0.0);
        tapeLp.setCutoff (m == 1 ? 9000.0 : 16000.0, osFs);
        tilt.setCutoff (800.0, osFs);
        const bool useLowCut = lowCut.get() > 11.0f, useHiCut = hiCut.get() < 21000.0f, useThump = thump.on();
        const float lowTilt = dbToGain (-6.0f * tl), highTilt = dbToGain (6.0f * tl);
        dcA = (float) std::exp (-2.0 * BiquadCoeffs::pi * 12.0 / osFs);

        // copie seche, passee dans le meme sur-echantillonnage pour que le melange reste en phase
        for (int ch = 0; ch < 2; ++ch)
            dry.copyFrom (ch, 0, buf, ch, 0, n);

        juce::dsp::AudioBlock<float> wetBlock (buf.getArrayOfWritePointers(), 2, (size_t) n);
        juce::dsp::AudioBlock<float> dryBlock (dry.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = osWet.processSamplesUp (wetBlock);
        auto upDry = osDry.processSamplesUp (dryBlock);
        const int N = (int) up.getNumSamples();

        // compensation approximative du volume
        for (int i = 0; i < N; ++i)
        {
            const float g = driveSm.getNextValue();
            const float comp = 1.0f / std::sqrt (g);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* x = up.getChannelPointer ((size_t) ch);
                float s = x[i];
                if (useLowCut) s = preHigh.process (s, ch);
                if (useThump)  s = thumpF.process (s, ch);
                s = shape (m, s * g, b, ch) * comp;
                if (m == 1) s = tapeLp.lp (s, ch);
                // inclinaison grave/aigu apres la saturation
                const float lo = tilt.lp (s, ch);
                s = lo * lowTilt + (s - lo) * highTilt;
                if (useHiCut) s = postHi.process (s, ch);
                // bloqueur de continu (le biais cree un offset)
                const float y = s - dcIn[ch] + dcA * dc[ch];
                dcIn[ch] = s; dc[ch] = y;
                x[i] = y;
            }
        }
        (void) upDry;

        osWet.processSamplesDown (wetBlock);
        osDry.processSamplesDown (dryBlock);

        for (int i = 0; i < n; ++i)
        {
            const float on = onSm.getNextValue();
            const float wet = wetSm.getNextValue() * on;
            const float out = 1.0f + (trimSm.getNextValue() - 1.0f) * on;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* w = buf.getWritePointer (ch);
                const auto* d = dry.getReadPointer (ch);
                w[i] = (d[i] * (1.0f - wet) + w[i] * wet) * out;
            }
        }
    }

    bool isActive() const { return enabled.on() || onSm.isSmoothing(); }

    // Courbes de transfert. b = biais (asymetrie, harmoniques paires).
    // Version sans etat (le CRUSHER n'y fait que quantifier) : sert aussi a l'affichage.
    static float curve (int m, float x, float b) noexcept
    {
        switch (m)
        {
            case 0: // IRON : transformateur de console, doux et asymetrique
            {
                const float off = 0.35f * b;
                return std::tanh (x + off + 0.12f * x * x * (0.5f + b)) - std::tanh (off);
            }
            case 1: // TAPE : compression magnetique arrondie
            {
                const float y = x / std::pow (1.0f + std::pow (std::abs (x), 2.2f), 1.0f / 2.2f);
                return y + 0.08f * b * (y * y - 0.3f);
            }
            case 2: // CONSOLE : saturation d'etage de gain, dure aux extremites, brillante
            {
                const float y = x / (1.0f + std::abs (x));
                return 1.6f * y + 0.15f * b * y * y - 0.25f * y * y * y;
            }
            case 3: // TRIODE : tube asymetrique, chaleureux
            {
                const float xb = x + 0.6f * b;
                const float y = xb >= 0.0f ? 1.0f - std::exp (-xb) : -0.7f * (1.0f - std::exp (1.4f * xb));
                return y - (0.6f * b >= 0.0f ? 1.0f - std::exp (-0.6f * b) : 0.0f);
            }
            case 4: // PENTODE : plus agressif, ecretage plus franc
            {
                const float xb = 1.6f * x + 0.4f * b;
                return std::tanh (xb * xb * xb * 0.15f + xb) * 0.9f - std::tanh (0.4f * b) * 0.9f;
            }
            case 5: // CRUSHER (affichage : quantification seule)
            {
                const float steps = 4.0f + (1.0f - b) * 60.0f;
                return std::round (std::tanh (2.0f * x) * steps) / steps;
            }
            case 6: // FUZZ : ecretage quasi carre, mais derivable (les harmoniques tres hautes chutent vite,
                    // donc pas de repliement metallique parasite)
            {
                auto hard = [] (float v) { const float v4 = v * v * v * v; return v / std::sqrt (std::sqrt (1.0f + v4 * v4)); };
                return (hard (3.0f * x + b * 0.5f) - hard (b * 0.5f)) * 0.8f;
            }
            default: // FOLD : repliement d'onde, metallique
            {
                const float y = std::sin (x * 1.4f + b * 1.2f) - std::sin (b * 1.2f);
                return y * 0.9f;
            }
        }
    }


private:
    static BiquadCoeffs lowPassCoeffs (double fs, double f)
    {
        const double w = 2.0 * BiquadCoeffs::pi * std::min (f, fs * 0.45) / fs;
        const double alpha = std::sin (w) / (2.0 * 0.7071);
        const double c = std::cos (w);
        BiquadCoeffs k;
        const double a0 = 1 + alpha;
        k.b0 = (1 - c) / 2 / a0; k.b1 = (1 - c) / a0; k.b2 = (1 - c) / 2 / a0;
        k.a1 = -2 * c / a0; k.a2 = (1 - alpha) / a0;
        return k;
    }

    float shape (int m, float x, float b, int ch) noexcept
    {
        if (m != 5) return curve (m, x, b);
        // CRUSHER : saturation + reduction d'echantillonnage et de resolution
        const float y = std::tanh (2.0f * x);
        if (ch == 0 && ++crushCount >= 1 + (int) (b * 14.0f * (osFactor / 2))) crushCount = 0;
        if (crushCount == 0) crushHold[ch] = y;
        const float steps = 4.0f + (1.0f - b) * 60.0f;
        return std::round (crushHold[ch] * steps) / steps;
    }

    P mode, amount, tone, bias, mix, trim, lowCut, hiCut, thump, punish, enabled;
    juce::SmoothedValue<float> onSm { 1.0f };
    juce::dsp::Oversampling<float> osWet { 2 }, osDry { 2 };
    juce::SmoothedValue<float> wetSm;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> trimSm { 1.0f };
    juce::AudioBuffer<float> dry;
    Biquad preLow, preHigh, postHi, thumpF;
    OnePole tapeLp, tilt;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveSm { 1.0f };
    float dc[2] {}, dcIn[2] {}, dcA = 0.999f;
    float crushHold[2] {};
    int crushCount = 0;
    double fs = 44100.0;
};

//==============================================================================
// Rack 5 : laboratoire de glitch. Repetitions synchronisees (beat repeat), modulation en anneau,
// degradation numerique, et une legere reverb qui traine.
class GlitchRack
{
public:
    explicit GlitchRack (juce::AudioProcessorValueTreeState& s)
    {
        haze.bind (s, "glitch_haze"); decay.bind (s, "glitch_decay"); prob.bind (s, "glitch_prob");
        div.bind (s, "glitch_div"); chaos.bind (s, "glitch_chaos"); ring.bind (s, "glitch_ring");
        ringF.bind (s, "glitch_ringf"); crush.bind (s, "glitch_crush"); mix.bind (s, "glitch_mix");
    }

    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        hist.setSize (2, (int) (fs * 6.0) + 1, false, true, true);
        verb.setSize (2, maxBlock, false, true, true);
        reverb.setSampleRate (fs);
        verbHp.setCutoff (300.0, fs);
        verbLp.setCutoff (6000.0, fs);
        wetSm.reset (fs, 0.05);  wetSm.setCurrentAndTargetValue (mix.get());
        ringSm.reset (fs, 0.05); ringSm.setCurrentAndTargetValue (ring.get());
        hazeSm.reset (fs, 0.1);  hazeSm.setCurrentAndTargetValue (haze.get());
        reset();
    }

    void reset()
    {
        hist.clear();
        writePos = 0;
        active = false;
        lastSlot = -1;
        ringPhase = 0.0;
        ringMul = ringMulTarget = 1.0f;
        holdL = holdR = 0.0f; holdCount = 0;
        reverb.reset();
        verbHp.reset(); verbLp.reset();
    }

    void process (juce::AudioBuffer<float>& buf, int n, const TransportInfo& t)
    {
        const float p = prob.get();
        const double divBeats = Params::glitchDivBeats (div.choice());
        const float ch = chaos.get();
        ringSm.setTargetValue (ring.get());
        const float rf = ringF.get();
        const float cr = crush.get();
        wetSm.setTargetValue (mix.get());
        hazeSm.setTargetValue (haze.get());
        const int histLen = hist.getNumSamples();
        const double divSamples = divBeats * t.samplesPerBeat;
        const float fadeEvent = (float) (0.004 * fs);

        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        auto* hL = hist.getWritePointer (0);
        auto* hR = hist.getWritePointer (1);

        const int holdN = 1 + (int) (cr * cr * 32.0f);
        const float steps = std::pow (2.0f, 16.0f - cr * 12.0f);
        float act = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            hL[writePos] = inL; hR[writePos] = inR;

            // --- debut de division : decide d'un evenement de repetition
            const double ppq = t.ppqAtBlockStart + (double) i / t.samplesPerBeat;
            const long long slot = (long long) std::floor (ppq / divBeats);
            if (slot != lastSlot)
            {
                lastSlot = slot;
                if (eventLeft > 0) { /* evenement en cours : on continue */ }
                else if (p > 0.0f && rng.nextFloat() < p && divSamples > 16.0 && divSamples < histLen / 3)
                    startEvent (divSamples, ch);
                if (ch > 0.0f)
                    ringMulTarget = std::pow (2.0f, (rng.nextFloat() * 2.0f - 1.0f) * 1.5f * ch);
            }

            float yL = inL, yR = inR;

            if (eventLeft > 0)
            {
                const double local = std::fmod (eventPos * speed, (double) sliceLen);
                double idx = reverse ? (double) sliceLen - 1.0 - local : local;
                double rp = (double) sliceStart + idx;
                while (rp >= histLen) rp -= histLen;
                const int i0 = (int) rp;
                const int i1 = (i0 + 1) % histLen;
                const float fr = (float) (rp - i0);
                const float rL = hL[i0] + fr * (hL[i1] - hL[i0]);
                const float rR = hR[i0] + fr * (hR[i1] - hR[i0]);

                const float seg = (float) local;
                const float segFade = std::min (64.0f, (float) sliceLen * 0.25f);
                const float wSeg = std::min (1.0f, std::min (seg / segFade, ((float) sliceLen - seg) / segFade));
                const float e = std::min (1.0f, std::min ((float) eventPos / fadeEvent, (float) eventLeft / fadeEvent));

                yL = inL * (1.0f - e) + rL * wSeg * e;
                yR = inR * (1.0f - e) + rR * wSeg * e;
                ++eventPos; --eventLeft;
                act = 1.0f;
            }

            // --- modulation en anneau, la frequence derive avec le chaos
            const float ringAmt = ringSm.getNextValue();
            if (ringAmt > 0.0f)
            {
                ringMul += (ringMulTarget - ringMul) * 0.0005f;
                ringPhase += 2.0 * BiquadCoeffs::pi * rf * ringMul / fs;
                if (ringPhase > 2.0 * BiquadCoeffs::pi) ringPhase -= 2.0 * BiquadCoeffs::pi;
                const float m = (float) std::sin (ringPhase);
                yL = yL * (1.0f - ringAmt) + yL * m * ringAmt;
                yR = yR * (1.0f - ringAmt) + yR * m * ringAmt;
            }

            // --- degradation numerique
            if (cr > 0.0f)
            {
                if (++holdCount >= holdN) { holdCount = 0; holdL = yL; holdR = yR; }
                yL = std::round (holdL * steps) / steps;
                yR = std::round (holdR * steps) / steps;
            }

            const float wet = wetSm.getNextValue();
            L[i] = inL * (1.0f - wet) + yL * wet;
            R[i] = inR * (1.0f - wet) + yR * wet;

            if (++writePos >= histLen) writePos = 0;
        }

        // --- brume : reverb legere, filtree, ajoutee au signal
        const float hzStart = hazeSm.getCurrentValue();
        hazeSm.skip (n);
        const float hz = hazeSm.getCurrentValue();
        if (std::max (hz, hzStart) > 0.001f)
        {
            juce::Reverb::Parameters rp;
            rp.roomSize = 0.55f + 0.44f * decay.get();
            rp.damping = 0.45f;
            rp.wetLevel = 1.0f;
            rp.dryLevel = 0.0f;
            rp.width = 1.0f;
            reverb.setParameters (rp);

            for (int c = 0; c < 2; ++c)
            {
                const auto* s = buf.getReadPointer (c);
                auto* v = verb.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const float x = s[i] - verbHp.lp (s[i], c);
                    v[i] = verbLp.lp (x, c);
                }
            }
            reverb.processStereo (verb.getWritePointer (0), verb.getWritePointer (1), n);
            for (int c = 0; c < 2; ++c)
                buf.addFromWithRamp (c, 0, verb.getReadPointer (c), n, hzStart * hzStart * 0.6f, hz * hz * 0.6f);
        }
        activity.store (act, std::memory_order_relaxed);
    }

    std::atomic<float> activity { 0.0f };

private:
    void startEvent (double divSamples, float ch)
    {
        const int len = (int) divSamples;
        // on repete la division qui vient de passer (deja enregistree)
        sliceStart = writePos - len;
        if (sliceStart < 0) sliceStart += hist.getNumSamples();

        static const int subdivs[] = { 1, 2, 4, 8 };
        int pick = 0;
        const float r = rng.nextFloat();
        if (r < ch * 0.9f) pick = 1 + rng.nextInt (juce::jlimit (1, 3, 1 + (int) (ch * 3.0f)));
        sliceLen = std::max (16, len / subdivs[juce::jlimit (0, 3, pick)]);

        reverse = rng.nextFloat() < ch * 0.35f;
        speed = rng.nextFloat() < ch * 0.25f ? 0.5 : 1.0;
        eventLeft = len * (rng.nextFloat() < ch * 0.5f ? 2 : 1);
        eventPos = 0;
    }

    P haze, decay, prob, div, chaos, ring, ringF, crush, mix;
    juce::AudioBuffer<float> hist, verb;
    juce::SmoothedValue<float> wetSm, ringSm, hazeSm;
    juce::Reverb reverb;
    OnePole verbHp, verbLp;
    juce::Random rng { 0x5eed };
    int writePos = 0;
    bool active = false;
    long long lastSlot = -1;
    int sliceStart = 0, sliceLen = 1, eventLeft = 0, eventPos = 0;
    bool reverse = false;
    double speed = 1.0;
    double ringPhase = 0.0;
    float ringMul = 1.0f, ringMulTarget = 1.0f;
    float holdL = 0.0f, holdR = 0.0f;
    int holdCount = 0;
    double fs = 44100.0;
};
