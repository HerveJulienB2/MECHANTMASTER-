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

int main()
{
    ScopedJuceInitialiser_GUI init;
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
    return bad || maxOut > 1.0f || ! lufsOk ? 1 : 0;
}
