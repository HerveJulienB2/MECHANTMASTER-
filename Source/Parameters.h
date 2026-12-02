#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>

// Tous les parametres du plugin, regroupes par rack.
namespace Params
{
    // Les cinq racks, dans leur ordre par defaut.
    enum Rack { eq = 0, comp, duck, drive, glitch, glue, space, numRacks };

    inline const char* rackKey (int r)
    {
        static const char* keys[] = { "eq", "comp", "duck", "drive", "glitch", "glue", "space" };
        return keys[juce::jlimit (0, numRacks - 1, r)];
    }

    inline juce::String onId (int r) { return juce::String (rackKey (r)) + "_on"; }

    inline const juce::StringArray compRatioNames   { "1.5", "2", "4", "10", "SMASH" };
    inline const juce::StringArray compAttackNames  { "0.1", "0.3", "1", "3", "10", "30" };
    inline const juce::StringArray compReleaseNames { "0.1", "0.3", "0.6", "1.2", "AUTO" };
    inline const juce::StringArray duckSourceNames  { "LFO", "EXT", "LFO+EXT" };
    inline const juce::StringArray duckRateNames    { "1/16", "1/8", "1/4", "1/2", "1 BAR" };
    inline const juce::StringArray driveModeNames   { "IRON", "TAPE", "CONSOLE", "TRIODE", "PENTODE", "CRUSHER", "FUZZ", "FOLD" };
    inline const juce::StringArray glitchDivNames   { "1/32", "1/16", "1/8", "1/4" };
    inline const juce::StringArray gluePitchNames   { "-12", "-5", "0", "+7", "+12" };
    inline const juce::StringArray analogModelNames { "CLASS A", "VCA", "TAPE" };
    inline bool hasAutoGain (int r) { return r != duck; }
    inline juce::String autoId (int r) { return juce::String (rackKey (r)) + "_auto"; }
    inline const juce::StringArray lufsTargetNames  { "-6 LOUD", "-9 CLUB", "-14 STREAM", "-23 BROADCAST" };
    inline float gluePitchSemis (int i) { static const float v[] = { -12.0f, -5.0f, 0.0f, 7.0f, 12.0f }; return v[juce::jlimit (0, 4, i)]; }
    inline float lufsTarget (int i)     { static const float v[] = { -6.0f, -9.0f, -14.0f, -23.0f }; return v[juce::jlimit (0, 3, i)]; }

    inline float compRatio (int i)   { static const float v[] = { 1.5f, 2.0f, 4.0f, 10.0f, 30.0f }; return v[juce::jlimit (0, 4, i)]; }
    inline float compAttackMs (int i){ static const float v[] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f }; return v[juce::jlimit (0, 5, i)]; }
    inline float compReleaseS (int i){ static const float v[] = { 0.1f, 0.3f, 0.6f, 1.2f, -1.0f }; return v[juce::jlimit (0, 4, i)]; }
    inline double duckRateBeats (int i)   { static const double v[] = { 0.25, 0.5, 1.0, 2.0, 4.0 }; return v[juce::jlimit (0, 4, i)]; }
    inline double glitchDivBeats (int i)  { static const double v[] = { 0.125, 0.25, 0.5, 1.0 }; return v[juce::jlimit (0, 3, i)]; }

    inline juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return juce::NormalisableRange<float> (
            lo, hi,
            [] (float s, float e, float v) { return s * std::pow (e / s, v); },
            [] (float s, float e, float v) { return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s); },
            [] (float s, float e, float v) { return juce::jlimit (s, e, v); });
    }

    inline juce::String hzText (float f)
    {
        if (f >= 1000.0f) return juce::String (f / 1000.0f, f < 10000.0f ? 2 : 1) + " kHz";
        return juce::String (juce::roundToInt (f)) + " Hz";
    }

    inline float hzFromText (const juce::String& t)
    {
        const float v = t.getFloatValue();
        return t.containsIgnoreCase ("k") ? v * 1000.0f : v;
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;
        int version = 1;

        auto addFloat = [&] (const String& id, const String& name, NormalisableRange<float> range, float def,
                             std::function<String (float, int)> toText = nullptr,
                             std::function<float (const String&)> fromText = nullptr)
        {
            auto attrs = AudioParameterFloatAttributes();
            if (toText)   attrs = attrs.withStringFromValueFunction (toText);
            if (fromText) attrs = attrs.withValueFromStringFunction (fromText);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, version }, name, range, def, attrs));
        };

        auto addHz = [&] (const String& id, const String& name, float lo, float hi, float def)
        {
            addFloat (id, name, logRange (lo, hi), def, [] (float v, int) { return hzText (v); }, hzFromText);
        };

        auto addDb = [&] (const String& id, const String& name, float lo, float hi, float def)
        {
            addFloat (id, name, NormalisableRange<float> (lo, hi, 0.1f), def,
                      [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; },
                      [] (const String& t) { return t.getFloatValue(); });
        };

        auto addPct = [&] (const String& id, const String& name, float def)
        {
            addFloat (id, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
                      [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; },
                      [] (const String& t) { return t.getFloatValue() / 100.0f; });
        };

        auto addMs = [&] (const String& id, const String& name, float lo, float hi, float def)
        {
            addFloat (id, name, logRange (lo, hi), def,
                      [] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; },
                      [] (const String& t) { return t.getFloatValue(); });
        };

        auto addChoice = [&] (const String& id, const String& name, const StringArray& items, int def)
        {
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, version }, name, items, def));
        };

        auto addBool = [&] (const String& id, const String& name, bool def)
        {
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, version }, name, def));
        };

        // --- Entree / sortie -------------------------------------------------
        addDb  ("in_gain",  "Input Gain", -24.0f, 24.0f, 0.0f);
        addDb  ("out_gain", "Output Gain", -24.0f, 12.0f, 0.0f);
        addBool ("clip_on", "Clipper", true);
        addDb  ("ceiling",  "Ceiling", -12.0f, 0.0f, -0.3f);
        addBool ("analog_on", "Analog", true);
        addChoice ("analog_model", "Analog Model", analogModelNames, 0);
        addDb  ("analog_drive", "Analog Drive", 0.0f, 18.0f, 4.0f);
        addPct ("autogain", "Auto Gain", 0.0f);
        for (int r = 0; r < numRacks; ++r)
            if (hasAutoGain (r))
                addBool (autoId (r), String (rackKey (r)).toUpperCase() + " Auto Gain", false);

        // --- Rack 1 : EQ de console -------------------------------------------
        addBool ("eq_on", "EQ On", true);
        addHz  ("eq_hpf",   "EQ High-Pass", 10.0f, 300.0f, 10.0f);
        addHz  ("eq_low_f", "EQ Low Freq", 30.0f, 450.0f, 80.0f);
        addDb  ("eq_low_g", "EQ Low Gain", -15.0f, 15.0f, 0.0f);
        addHz  ("eq_lm_f",  "EQ Low-Mid Freq", 120.0f, 2000.0f, 400.0f);
        addDb  ("eq_lm_g",  "EQ Low-Mid Gain", -15.0f, 15.0f, 0.0f);
        addFloat ("eq_lm_q", "EQ Low-Mid Q", logRange (0.3f, 5.0f), 0.8f);
        addHz  ("eq_hm_f",  "EQ High-Mid Freq", 600.0f, 9000.0f, 3000.0f);
        addDb  ("eq_hm_g",  "EQ High-Mid Gain", -15.0f, 15.0f, 0.0f);
        addFloat ("eq_hm_q", "EQ High-Mid Q", logRange (0.3f, 5.0f), 0.8f);
        addHz  ("eq_air_f", "EQ Air Freq", 2500.0f, 20000.0f, 12000.0f);
        addDb  ("eq_air_g", "EQ Air Gain", -12.0f, 15.0f, 0.0f);

        // --- Rack 2 : compresseur de bus ----------------------------------------
        addBool ("comp_on", "Comp On", true);
        addDb  ("comp_thresh", "Comp Threshold", -40.0f, 0.0f, -12.0f);
        addChoice ("comp_ratio",   "Comp Ratio",   compRatioNames, 2);
        addChoice ("comp_attack",  "Comp Attack",  compAttackNames, 3);
        addChoice ("comp_release", "Comp Release", compReleaseNames, 4);
        addDb  ("comp_makeup", "Comp Makeup", 0.0f, 24.0f, 0.0f);
        addHz  ("comp_schpf", "Comp SC High-Pass", 20.0f, 300.0f, 20.0f);
        addPct ("comp_mix", "Comp Mix", 1.0f);

        // --- Rack 3 : sidechain / pompe -----------------------------------------
        addBool ("duck_on", "Duck On", false);
        addChoice ("duck_source", "Duck Source", duckSourceNames, 0);
        addChoice ("duck_rate",   "Duck Rate",   duckRateNames, 2);
        addPct ("duck_depth", "Duck Depth", 0.6f);
        addMs  ("duck_attack", "Duck Attack", 0.5f, 60.0f, 4.0f);
        addPct ("duck_release", "Duck Release", 0.55f);
        addFloat ("duck_curve", "Duck Curve", NormalisableRange<float> (0.3f, 4.0f, 0.01f, 0.6f), 1.6f);
        addDb  ("duck_thresh", "Duck Ext Threshold", -60.0f, 0.0f, -24.0f);
        addBool ("duck_lowonly", "Duck Lows Only", false);

        // --- Rack 4 : saturation / distorsion -----------------------------------
        addBool ("drive_on", "Drive On", true);
        addChoice ("drive_mode", "Drive Mode", driveModeNames, 0);
        addDb  ("drive_amount", "Drive", 0.0f, 36.0f, 6.0f);
        addFloat ("drive_tone", "Drive Tone", NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f);
        addPct ("drive_bias", "Drive Bias", 0.15f);
        addPct ("drive_mix", "Drive Mix", 1.0f);
        addDb  ("drive_trim", "Drive Trim", -24.0f, 6.0f, 0.0f);
        addHz  ("drive_lowcut", "Drive Low Cut", 10.0f, 500.0f, 10.0f);
        addHz  ("drive_hicut", "Drive High Cut", 1500.0f, 22000.0f, 22000.0f);
        addBool ("drive_thump", "Drive Thump", false);
        addBool ("drive_punish", "Drive Punish", false);

        // --- Rack 5 : glitch / laboratoire --------------------------------------
        addBool ("glitch_on", "Glitch On", false);
        addPct ("glitch_haze", "Glitch Haze", 0.15f);
        addPct ("glitch_decay", "Glitch Decay", 0.7f);
        addPct ("glitch_prob", "Glitch Stutter", 0.2f);
        addChoice ("glitch_div", "Glitch Division", glitchDivNames, 1);
        addPct ("glitch_chaos", "Glitch Chaos", 0.35f);
        addPct ("glitch_ring", "Glitch Ring", 0.0f);
        addHz  ("glitch_ringf", "Glitch Ring Freq", 20.0f, 3000.0f, 220.0f);
        addPct ("glitch_crush", "Glitch Crush", 0.0f);
        addPct ("glitch_mix", "Glitch Mix", 1.0f);

        // --- Rack 6 : glue (grains + reverberation) ------------------------------
        addBool ("glue_on", "Glue On", false);
        addPct ("glue_blend", "Glue Blend", 0.18f);
        addMs  ("glue_grain", "Glue Grain Size", 10.0f, 400.0f, 80.0f);
        addPct ("glue_density", "Glue Density", 0.4f);
        addPct ("glue_spray", "Glue Spray", 0.3f);
        addChoice ("glue_pitch", "Glue Pitch", gluePitchNames, 2);
        addPct ("glue_size", "Glue Size", 0.7f);
        addFloat ("glue_decay", "Glue Decay", logRange (0.3f, 12.0f), 2.4f,
                  [] (float v, int) { return String (v, 1) + " s"; }, [] (const String& t) { return t.getFloatValue(); });
        addPct ("glue_damp", "Glue Damp", 0.4f);
        addPct ("glue_duck", "Glue Duck", 0.5f);
        addBool ("glue_freeze", "Glue Freeze", false);

        // --- Rack 7 : space (image stereo, basses mono) ---------------------------
        addBool ("space_on", "Space On", true);
        addBool ("space_monobass", "Space Mono Bass", true);
        addHz  ("space_monofreq", "Space Mono Below", 40.0f, 400.0f, 120.0f);
        addFloat ("space_width", "Space Width", NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f,
                  [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; },
                  [] (const String& t) { return t.getFloatValue() / 100.0f; });
        addDb  ("space_sideair", "Space Side Air", -6.0f, 9.0f, 0.0f);
        addHz  ("space_airfreq", "Space Air Freq", 2000.0f, 16000.0f, 6000.0f);
        addPct ("space_depth", "Space Depth", 0.0f);
        addFloat ("space_balance", "Space Balance", NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
                  [] (float v, int) { return std::abs (v) < 0.005f ? String ("C") : (v < 0 ? "L" : "R") + String (roundToInt (std::abs (v) * 100.0f)); },
                  [] (const String& t) { return t.startsWithIgnoreCase ("L") ? -t.substring (1).getFloatValue() / 100.0f
                                                 : t.startsWithIgnoreCase ("R") ? t.substring (1).getFloatValue() / 100.0f : 0.0f; });
        addBool ("space_monocheck", "Space Mono Check", false);

        // --- Mesure ---------------------------------------------------------------
        addChoice ("lufs_target", "LUFS Target", lufsTargetNames, 1);

        return layout;
    }
}
