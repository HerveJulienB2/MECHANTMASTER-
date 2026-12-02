// Test hors-ligne du moteur audio : bruit rose + kick synthetique a travers tous les racks.
#include "../Source/PluginProcessor.h"
#include <cstdio>

using namespace juce;

static void setParam (MechantProcessor& p, const String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static bool loudnessTest (double fs)
{
    // EBU Tech 3341 : sinus 1 kHz a -23 dBFS sur les deux voies -> -23,0 LUFS (+/- 0,1)
    LoudnessMeter m;
    m.prepare (fs);
    const float a = std::pow (10.0f, -23.0f / 20.0f);
    std::vector<float> L (512), R (512);
    long n = 0;
    for (int b = 0; b < (int) (fs * 20 / 512); ++b)
    {
        for (int i = 0; i < 512; ++i, ++n)
            L[(size_t) i] = R[(size_t) i] = a * (float) std::sin (2.0 * 3.141592653589793 * 1000.0 * (double) n / fs);
        m.process (L.data(), R.data(), 512);
    }
    std::printf ("LUFS @%.0f Hz : M %.2f  S %.2f  I %.2f  LRA %.2f  TP %.2f dBTP\n", fs,
                 m.momentary.load(), m.shortTerm.load(), m.integrated.load(), m.lra.load(), m.truePeakDb.load());
    return std::abs (m.integrated.load() + 23.0f) < 0.1f;
}

// Basses mono : un 50 Hz en opposition de phase doit disparaitre, un 2 kHz en opposition doit rester.
static bool monoBassTest()
{
    MechantProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    for (auto id : { "eq_on", "comp_on", "duck_on", "drive_on", "glitch_on", "glue_on" }) setParam (p, id, 0.0f);
    setParam (p, "space_on", 1.0f); setParam (p, "space_monobass", 1.0f); setParam (p, "space_monofreq", 150.0f);
    setParam (p, "clip_on", 0.0f);
    double side[2] {};
    const float freqs[2] = { 50.0f, 2000.0f };
    for (int f = 0; f < 2; ++f)
    {
        long n = 0; double acc = 0;
        for (int b = 0; b < 200; ++b)
        {
            AudioBuffer<float> buf (2, 512); MidiBuffer midi;
            for (int i = 0; i < 512; ++i, ++n)
            {
                const float x = 0.3f * std::sin (2.0f * 3.14159265f * freqs[f] * (float) n / 48000.0f);
                buf.setSample (0, i, x); buf.setSample (1, i, -x);
            }
            p.processBlock (buf, midi);
            if (b > 100) for (int i = 0; i < 512; ++i) { const float s = 0.5f * (buf.getSample (0, i) - buf.getSample (1, i)); acc += s * s; }
        }
        side[f] = std::sqrt (acc / (99.0 * 512)) / (0.3 / std::sqrt (2.0));
    }
    std::printf ("mono bass : side 50 Hz %.1f dB, side 2 kHz %.1f dB\n", 20 * std::log10 (side[0] + 1e-9), 20 * std::log10 (side[1] + 1e-9));
    return side[0] < 0.1 && side[1] > 0.9;
}

// Mesures de qualite : transparence (tout coupe), repliement de l'ecreteur et du drive, auto-gain.
static MechantProcessor* makeBare (double fs)
{
    auto* p = new MechantProcessor();
    p->setPlayConfigDetails (2, 2, fs, 512);
    p->prepareToPlay (fs, 512);
    for (auto id : { "eq_on", "comp_on", "duck_on", "drive_on", "glitch_on", "glue_on", "space_on", "analog_on", "clip_on" })
        setParam (*p, id, 0.0f);
    return p;
}

// Envoie une sinusoide, renvoie la sortie (apres stabilisation) dans out
static void runSine (MechantProcessor& p, double fs, float freq, float amp, std::vector<float>& in, std::vector<float>& out, int total)
{
    in.assign ((size_t) total, 0.0f); out.assign ((size_t) total, 0.0f);
    for (int start = 0; start < total; start += 512)
    {
        AudioBuffer<float> buf (2, 512); MidiBuffer midi;
        for (int i = 0; i < 512; ++i)
        {
            const float x = amp * (float) std::sin (2.0 * 3.141592653589793 * freq * (double) (start + i) / fs);
            in[(size_t) (start + i)] = x;
            buf.setSample (0, i, x); buf.setSample (1, i, x);
        }
        p.processBlock (buf, midi);
        for (int i = 0; i < 512; ++i) out[(size_t) (start + i)] = buf.getSample (0, i);
    }
}

// part de l'energie hors harmoniques de f (repliement), en dB, sur une fenetre de Blackman-Harris
static double aliasDb (const std::vector<float>& x, double fs, double f)
{
    const int order = 15, N = 1 << order;
    std::vector<float> d ((size_t) (2 * N), 0.0f);
    const size_t off = x.size() - (size_t) N;
    for (int i = 0; i < N; ++i)
    {
        const double t = 2.0 * 3.141592653589793 * i / (N - 1);
        const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
        d[(size_t) i] = (float) (x[off + (size_t) i] * w);
    }
    dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (d.data());
    double harm = 0, other = 0;
    for (int k = 1; k < N / 2; ++k)
    {
        const double fk = k * fs / N;
        const double e = (double) d[(size_t) k] * d[(size_t) k];
        const double h = fk / f;
        const bool isHarm = std::abs (h - std::round (h)) * f < 6.0 * fs / N;
        if (isHarm) harm += e;
        else if (fk < 20000.0) other += e;      // le repliement au-dessus de 20 kHz est inaudible
    }
    return 10.0 * std::log10 (other / harm + 1e-30);
}

static bool qualityTests()
{
    bool ok = true;
    for (double fs : { 44100.0, 48000.0 })
    {
        // 1. transparence : tout coupe, la sortie doit etre l'entree retardee
        std::unique_ptr<MechantProcessor> p (makeBare (fs));
        const int lat = p->getLatencySamples();
        for (float f : { 100.0f, 1000.0f, 10000.0f, 18000.0f })
        {
            std::vector<float> in, out;
            runSine (*p, fs, f, 0.5f, in, out, 512 * 200);
            double err = 0, ref = 0, gIn = 0, gOut = 0;
            for (size_t i = 512 * 100; i < out.size(); ++i)
            {
                const float e = out[i] - in[i - (size_t) lat];
                err += e * e; ref += in[i - (size_t) lat] * in[i - (size_t) lat];
                gIn += in[i] * in[i]; gOut += out[i] * out[i];
            }
            const double nullDb = 10 * std::log10 (err / ref + 1e-30);
            int bestLag = lat; double bestErr = 1e30;
            for (int L = lat - 12; L <= lat + 12; ++L)
            {
                double e2 = 0;
                for (size_t i = 512 * 100; i < out.size(); ++i) { const float e = out[i] - in[i - (size_t) L]; e2 += e * e; }
                if (e2 < bestErr) { bestErr = e2; bestLag = L; }
            }
            if (bestLag != lat) std::printf ("   latence reelle %d (annoncee %d), residu %.1f dB\n", bestLag, lat, 10 * std::log10 (bestErr / ref + 1e-30));
            const double gainDb = 10 * std::log10 (gOut / gIn);
            std::printf ("transparence %5.0f Hz @%.0f : gain %+.3f dB, residu %.1f dB\n", f, fs, gainDb, nullDb);
            if (std::abs (gainDb) > 0.05 || (f < 15000.0f && nullDb > -60.0)) ok = false;
        }

        // 2. repliement : ecreteur pousse de +9 dB avec un sinus a 7 kHz
        p.reset (makeBare (fs));
        setParam (*p, "clip_on", 1.0f); setParam (*p, "out_gain", 9.0f);
        {
            std::vector<float> in, out;
            runSine (*p, fs, 7001.0f, 0.9f, in, out, 512 * 160);
            const double a = aliasDb (out, fs, 7001.0);
            std::printf ("repliement ecreteur 7 kHz +9 dB @%.0f : %.1f dB\n", fs, a);
            if (a > -70.0) ok = false;
        }

        // 3. repliement du drive (FUZZ, le plus dur) a 5 kHz
        p.reset (makeBare (fs));
        setParam (*p, "drive_on", 1.0f); setParam (*p, "drive_mode", 6.0f); setParam (*p, "drive_amount", 12.0f);
        setParam (*p, "drive_bias", 0.0f);
        {
            std::vector<float> in, out;
            runSine (*p, fs, 5003.0f, 0.5f, in, out, 512 * 160);
            const double a = aliasDb (out, fs, 5003.0);
            std::printf ("repliement drive FUZZ 5 kHz @%.0f : %.1f dB\n", fs, a);
        }

        // 4. etage analogique : distorsion et volume a reglage par defaut, sinus 100 Hz a -12 dBFS
        for (int model = 0; model < 3; ++model)
        {
            p.reset (makeBare (fs));
            setParam (*p, "analog_on", 1.0f); setParam (*p, "analog_model", (float) model); setParam (*p, "analog_drive", 4.0f);
            std::vector<float> in, out;
            runSine (*p, fs, 1000.0f, 0.25f, in, out, 512 * 160);
            double gIn = 0, gOut = 0;
            for (size_t i = 512 * 80; i < out.size(); ++i) { gIn += in[i] * in[i]; gOut += out[i] * out[i]; }
            // THD : energie hors fondamentale
            const int order = 15, N = 1 << order;
            std::vector<float> d ((size_t) (2 * N), 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const double t = 2.0 * 3.141592653589793 * i / (N - 1);
                d[(size_t) i] = (float) (out[out.size() - (size_t) N + (size_t) i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)));
            }
            dsp::FFT fft (order); fft.performFrequencyOnlyForwardTransform (d.data());
            const int k0 = (int) std::round (1000.0 * N / fs);
            double fund = 0, rest = 0;
            for (int k = 1; k < N / 2; ++k) ((std::abs (k - k0) <= 6) ? fund : rest) += (double) d[(size_t) k] * d[(size_t) k];
            std::printf ("analogique %-7s @%.0f : gain %+.2f dB, THD %.3f %%\n", Params::analogModelNames[model].toRawUTF8(), fs,
                         10 * std::log10 (gOut / gIn), 100.0 * std::sqrt (rest / fund));
        }

        // 5. auto-gain : EQ +10 dB de grave, l'auto-gain doit ramener le volume
        p.reset (makeBare (fs));
        setParam (*p, "eq_on", 1.0f); setParam (*p, "eq_low_g", 12.0f); setParam (*p, "eq_low_f", 200.0f); setParam (*p, "eq_auto", 1.0f);
        {
            std::vector<float> in, out;
            runSine (*p, fs, 150.0f, 0.1f, in, out, 512 * 600);
            double gIn = 0, gOut = 0;
            for (size_t i = out.size() - 48000; i < out.size(); ++i) { gIn += in[i] * in[i]; gOut += out[i] * out[i]; }
            const double g = 10 * std::log10 (gOut / gIn);
            std::printf ("auto-gain EQ +12 dB @%.0f : ecart restant %+.2f dB (auto %+.1f dB)\n", fs, g, p->rackAg[Params::eq].currentDb.load());
            if (std::abs (g) > 1.0) ok = false;
        }
    }
    return ok;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc > 1 && String (argv[1]) == "lat")
    {
        using OS = dsp::Oversampling<float>;
        for (float w2 : { 0.10f, 0.12f, 0.14f })
            for (float w3 : { 0.14f, 0.16f, 0.18f, 0.2f, 0.22f, 0.25f, 0.28f, 0.3f })
            {
                OS os (2);
                os.addOversamplingStage (OS::filterHalfBandFIREquiripple, 0.05f, -90.0f, 0.05f, -90.0f);
                os.addOversamplingStage (OS::filterHalfBandFIREquiripple, w2, -80.0f, w2, -80.0f);
                os.addOversamplingStage (OS::filterHalfBandFIREquiripple, w3, -75.0f, w3, -75.0f);
                os.initProcessing (512);
                std::printf ("w2 %.2f w3 %.2f -> %.3f\n", w2, w3, os.getLatencyInSamples());
            }
        return 0;
    }
    const bool qualityOk = qualityTests();
    {
        MechantProcessor fresh;
        std::printf ("latence annoncee avant preparation : %d\n", fresh.getLatencySamples());
    }
    const bool lufsOk = loudnessTest (48000.0) && loudnessTest (44100.0) && monoBassTest();
    MechantProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    for (auto id : { "eq_on", "comp_on", "duck_on", "drive_on", "glitch_on", "glue_on", "space_on" }) setParam (p, id, 1.0f);
    setParam (p, "eq_low_g", 4.0f); setParam (p, "eq_air_g", 4.0f); setParam (p, "eq_hpf", 30.0f);
    setParam (p, "comp_thresh", -24.0f); setParam (p, "comp_ratio", 4.0f);
    setParam (p, "glitch_prob", 0.8f); setParam (p, "glitch_ring", 0.3f); setParam (p, "glitch_crush", 0.3f);
    setParam (p, "glitch_haze", 0.5f); setParam (p, "space_width", 1.5f); setParam (p, "space_depth", 0.5f); setParam (p, "space_sideair", 4.0f); setParam (p, "glitch_chaos", 1.0f);

    Random rnd (1);
    const int blocks = 48000 * 8 / 512;
    float maxOut = 0.0f; bool bad = false; double sum = 0.0; long count = 0;

    for (int mode = 0; mode < 8; ++mode)
    {
        setParam (p, "drive_mode", (float) mode);
        setParam (p, "drive_amount", 18.0f);
        float modeMax = 0.0f, duckMin = 1.0f, glitchAct = 0.0f;
        for (int b = 0; b < blocks / 8; ++b)
        {
            AudioBuffer<float> buf (2, 512);
            MidiBuffer midi;
            for (int i = 0; i < 512; ++i)
            {
                const long n = (long) (b * 512 + i);
                const float t = (float) (n % 24000) / 48000.0f;
                const float kick = std::sin (2.0f * 3.14159f * (50.0f + 120.0f * std::exp (-t * 30.0f)) * t) * std::exp (-t * 8.0f);
                const float noise = (rnd.nextFloat() * 2.0f - 1.0f) * 0.1f;
                buf.setSample (0, i, 0.6f * kick + noise);
                buf.setSample (1, i, 0.6f * kick - noise);
            }
            p.processBlock (buf, midi);
            duckMin = std::min (duckMin, duckMin);
            duckMin = std::min (duckMin, p.duckRack.currentGain.load());
            glitchAct += p.glitchRack.activity.load();
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                {
                    const float x = buf.getSample (ch, i);
                    if (! std::isfinite (x)) bad = true;
                    modeMax = std::max (modeMax, std::abs (x));
                    sum += x * x; ++count;
                }
        }
        std::printf ("mode %d (%s) peak %.3f  GR %.1f dB  duck %.2f\n", mode,
                     Params::driveModeNames[mode].toRawUTF8(), modeMax,
                     p.compRack.gainReduction.load(), duckMin);
        std::printf ("   glitch active in %.0f blocks\n", glitchAct);
        maxOut = std::max (maxOut, modeMax);
    }
    // reordonnancement en cours de lecture
    p.setOrder ({ 6, 5, 4, 3, 2, 1, 0 });
    AudioBuffer<float> buf (2, 512); MidiBuffer midi; buf.clear(); p.processBlock (buf, midi);

    std::printf ("peak %.3f rms %.4f latency %d %s\n", maxOut, std::sqrt (sum / (double) count), p.getLatencySamples(),
                 bad ? "NaN/INF DETECTED" : "ok");
    std::printf ("output I %.1f LUFS, grains %.0f, corr %.2f, LUFS test %s\n", p.loudness.integrated.load(), p.glueRack.activeGrains.load(), p.spaceRack.correlation.load(), lufsOk ? "ok" : "FAILED");
    std::printf ("tests de qualite : %s\n", qualityOk ? "ok" : "ECHEC");
    return bad || maxOut > 1.0f || ! lufsOk || ! qualityOk ? 1 : 0;
}
