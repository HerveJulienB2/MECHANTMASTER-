// Test hors-ligne du moteur audio : bruit rose + kick synthetique a travers tous les racks.
#include "../Source/PluginProcessor.h"
#include <cstdio>

using namespace juce;

static void setParam (MechantProcessor& p, const String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    MechantProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    for (auto id : { "eq_on", "comp_on", "duck_on", "drive_on", "glitch_on" }) setParam (p, id, 1.0f);
    setParam (p, "eq_low_g", 4.0f); setParam (p, "eq_air_g", 4.0f); setParam (p, "eq_hpf", 30.0f);
    setParam (p, "comp_thresh", -24.0f); setParam (p, "comp_ratio", 4.0f);
    setParam (p, "glitch_prob", 0.8f); setParam (p, "glitch_ring", 0.3f); setParam (p, "glitch_crush", 0.3f);
    setParam (p, "glitch_haze", 0.5f); setParam (p, "glitch_chaos", 1.0f);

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
    p.setOrder ({ 4, 3, 2, 1, 0 });
    AudioBuffer<float> buf (2, 512); MidiBuffer midi; buf.clear(); p.processBlock (buf, midi);

    std::printf ("peak %.3f rms %.4f latency %d %s\n", maxOut, std::sqrt (sum / (double) count), p.getLatencySamples(),
                 bad ? "NaN/INF DETECTED" : "ok");
    return bad || maxOut > 1.0f ? 1 : 0;
}
