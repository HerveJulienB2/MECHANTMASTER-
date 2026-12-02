#pragma once

#include "UiCommon.h"
#include "PluginProcessor.h"

namespace Ui
{
    using APVTS = AudioProcessorValueTreeState;

    //==========================================================================================
    // Description d'un potard de rack
    struct KnobDef
    {
        const char* label;
        const char* param;
        FilmKnob::Kind kind = FilmKnob::grey;
        bool big = false;
        bool sep = false;
        std::function<String (RangedAudioParameter&)> fmt = nullptr;
    };

    struct KeyDef
    {
        const char* label;
        const char* param;     // nullptr : simple voyant (ex. SC IN)
    };

    inline String stripDb (RangedAudioParameter& p)
    {
        return p.getCurrentValueAsText().upToFirstOccurrenceOf (" dB", false, false);
    }

    inline float rawValue (RangedAudioParameter& p) { return p.convertFrom0to1 (p.getValue()); }

    // filtre en butee : "OFF" plutot qu'une frequence sans effet
    inline std::function<String (RangedAudioParameter&)> offBelow (float v)
    {
        return [v] (RangedAudioParameter& p) { return rawValue (p) <= v ? String ("OFF") : p.getCurrentValueAsText(); };
    }
    inline std::function<String (RangedAudioParameter&)> offAbove (float v)
    {
        return [v] (RangedAudioParameter& p) { return rawValue (p) >= v ? String ("OFF") : p.getCurrentValueAsText(); };
    }

    //==========================================================================================
    // Ecran cathodique propre a chaque rack
    class CrtScreen : public Component
    {
    public:
        CrtScreen (MechantProcessor& p, int rackId) : proc (p), rack (rackId)
        {
            setOpaque (false);
            setInterceptsMouseClicks (false, false);
        }

        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            crtBackground (g, r, 4.0f);
            {
                Graphics::ScopedSaveState s (g);
                Path clip; clip.addRoundedRectangle (r, 4.0f);
                g.reduceClipRegion (clip);
                drawContent (g, r);
            }
            crtGlass (g, r, 4.0f);
            g.setFont (font (Fonts::get().mono500, 7.5f, 0.1f));
            g.setColour (phosphor.withAlpha (0.75f));
            g.drawText (label, r.reduced (6.0f, 3.0f).withHeight (10.0f), Justification::topLeft, false);
            glowText (g, readout, Rectangle<float> (r.getX(), r.getBottom() - 15.0f, r.getWidth() - 6.0f, 12.0f),
                      font (Fonts::get().mono600, 9.0f), Justification::centredRight);
        }

        void tick()
        {
            needle += (std::abs (proc.compRack.gainReduction.load()) - needle) * 0.35f;
            repaint();
        }

    private:
        float param (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

        void drawContent (Graphics& g, Rectangle<float> r)
        {
            const float W = r.getWidth(), H = r.getHeight();
            switch (rack)
            {
                case Params::eq:
                {
                    crtGrid (g, r, 6, 4);
                    label = String::fromUTF8 ("RÉPONSE 20 Hz – 20 kHz");
                    readout = String::fromUTF8 ("±15 dB");
                    EqRack::Settings s { param ("eq_hpf"), param ("eq_low_f"), param ("eq_low_g"), param ("eq_lm_f"), param ("eq_lm_g"),
                                         param ("eq_lm_q"), param ("eq_hm_f"), param ("eq_hm_g"), param ("eq_hm_q"), param ("eq_air_f"), param ("eq_air_g") };
                    BiquadCoeffs k[6];
                    EqRack::design (s, 48000.0, k);
                    const bool hp = s.hpf > 10.05f;
                    Path p;
                    for (int i = 0; i <= 120; ++i)
                    {
                        const double f = 20.0 * std::pow (1000.0, i / 120.0);
                        double m = 1.0;
                        for (int b = hp ? 0 : 2; b < 6; ++b) m *= k[b].magnitude (f, 48000.0);
                        const float db = jlimit (-15.0f, 15.0f, (float) (20.0 * std::log10 (std::max (m, 1e-6))));
                        const float x = r.getX() + W * (float) i / 120.0f;
                        const float y = r.getCentreY() - db / 15.0f * (H * 0.5f - 6.0f);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    g.setColour (phosphor.withAlpha (0.4f));
                    drawDashed (g, { r.getX(), r.getCentreY(), r.getRight(), r.getCentreY() });
                    glowStroke (g, p);
                    break;
                }
                case Params::comp:
                {
                    label = String::fromUTF8 ("RÉDUCTION DE GAIN");
                    readout = String::fromUTF8 ("−") + String (needle, 1) + " dB";
                    const float cx = r.getCentreX(), cy = r.getY() + H * 1.16f, rad = H * 0.89f;
                    auto pt = [&] (float deg, float rr) { const float a = degreesToRadians (deg); return Point<float> (cx + rr * std::sin (a), cy - rr * std::cos (a)); };
                    Path ticks, arc;
                    for (int i = 0; i <= 10; ++i)
                    {
                        const float d = -50.0f + 10.0f * (float) i;
                        ticks.startNewSubPath (pt (d, i % 5 == 0 ? rad - 9.0f : rad - 5.0f));
                        ticks.lineTo (pt (d, rad));
                    }
                    arc.addCentredArc (cx, cy, rad, rad, 0.0f, degreesToRadians (-50.0f), degreesToRadians (50.0f), true);
                    g.setColour (phosphor.withAlpha (0.5f));
                    g.strokePath (ticks, PathStrokeType (1.0f));
                    drawDashedPath (g, arc);
                    // aiguille : 0 dB a droite, 20 dB a gauche
                    const float deg = 50.0f - jlimit (0.0f, 20.0f, needle) / 20.0f * 100.0f;
                    Path n;
                    n.startNewSubPath (pt (deg, rad * 0.2f));
                    n.lineTo (pt (deg, rad + 2.0f));
                    glowStroke (g, n, 1.4f, 5.0f);
                    break;
                }
                case Params::duck:
                {
                    crtGrid (g, r, 4, 4);
                    const int rateIdx = (int) param ("duck_rate");
                    const double beats = Params::duckRateBeats (rateIdx);
                    const double bpm = proc.bpmForUi.load();
                    label = String::fromUTF8 ("ENVELOPPE · ") + Params::duckRateNames[rateIdx] + String::fromUTF8 (" · ") + String (roundToInt (bpm)) + " BPM";
                    const float depth = param ("duck_depth");
                    readout = depth > 0.001f ? String::fromUTF8 ("−") + String (roundToInt (std::abs (20.0f * std::log10 (std::max (1.0f - depth, 0.001f))))) + " dB" : "0 dB";
                    const double spb = 48000.0 * 60.0 / bpm;
                    const double cycle = beats * spb;
                    const float atk = std::max (1.0f, param ("duck_attack") * 48.0f);
                    const float rel = (float) cycle * jlimit (0.05f, 1.0f, param ("duck_release"));
                    const float cv = param ("duck_curve");
                    Path p;
                    const int cycles = 4;
                    for (int i = 0; i <= 200; ++i)
                    {
                        const double ph = std::fmod ((double) i / 200.0 * cycles, 1.0) * cycle;
                        float a;
                        if (ph < atk) a = (float) ph / atk;
                        else a = std::pow (1.0f - jlimit (0.0f, 1.0f, ((float) ph - atk) / std::max (1.0f, rel)), cv);
                        const float gn = 1.0f - depth * a;
                        const float x = r.getX() + W * (float) i / 200.0f;
                        const float y = r.getY() + 14.0f + (1.0f - gn) * (H - 24.0f);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    glowStroke (g, p);
                    // tete de lecture
                    const double ppq = proc.ppqForUi.load();
                    const float px = r.getX() + W * (float) (std::fmod (ppq / beats, (double) cycles) / cycles);
                    g.setColour (phosphor.withAlpha (0.4f));
                    drawDashed (g, { px, r.getY() + 12.0f, px, r.getBottom() });
                    break;
                }
                case Params::drive:
                {
                    crtGrid (g, r, 4, 4);
                    label = String::fromUTF8 ("COURBE DE TRANSFERT");
                    const int m = (int) param ("drive_mode");
                    readout = Params::driveModeNames[m];
                    const float gdb = param ("drive_amount") + (param ("drive_punish") > 0.5f ? 20.0f : 0.0f);
                    const float gn = std::pow (10.0f, gdb / 20.0f), comp = 1.0f / std::sqrt (gn);
                    const float b = param ("drive_bias");
                    float maxY = 1e-3f;
                    float ys[161];
                    for (int i = 0; i <= 160; ++i)
                    {
                        const float x = -1.0f + 2.0f * (float) i / 160.0f;
                        ys[i] = DriveRack::curve (m, x * gn, b) * comp;
                        maxY = std::max (maxY, std::abs (ys[i]));
                    }
                    Path p;
                    const float sc = 1.0f / std::max (1.0f, maxY);
                    for (int i = 0; i <= 160; ++i)
                    {
                        const float x = r.getX() + W * (float) i / 160.0f;
                        const float y = r.getCentreY() - ys[i] * sc * (H * 0.5f - 8.0f);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    g.setColour (phosphor.withAlpha (0.4f));
                    drawDashed (g, { r.getX() + 8.0f, r.getBottom() - 8.0f, r.getRight() - 8.0f, r.getY() + 8.0f });
                    glowStroke (g, p);
                    break;
                }
                case Params::glitch:
                {
                    crtGrid (g, r, 4, 2);
                    label = String::fromUTF8 ("ARTEFACTS · BEAT REPEAT");
                    const bool act = proc.glitchRack.activity.load() > 0.5f;
                    readout = act ? String ("REPEAT ") + Params::glitchDivNames[(int) param ("glitch_div")] : String ("--");
                    drawScope (g, r, proc.scope, 1.0f);
                    break;
                }
                case Params::glue:
                {
                    crtGrid (g, r, 4, 4);
                    label = String::fromUTF8 ("NUAGE DE GRAINS");
                    const int n = roundToInt (proc.glueRack.activeGrains.load());
                    readout = String (n) + " gr.";
                    Random rnd ((int64) (Time::getMillisecondCounter() / 90));
                    const float spray = param ("glue_spray");
                    for (int i = 0; i < n * 2 + 4; ++i)
                    {
                        const float x = r.getX() + rnd.nextFloat() * W;
                        const float y = r.getCentreY() + (rnd.nextFloat() - 0.5f) * (H - 22.0f) * (0.3f + 0.7f * spray);
                        g.setColour (phosphor.withAlpha (0.25f));
                        g.fillEllipse (x - 2.5f, y - 2.5f, 5.0f, 5.0f);
                        g.setColour (phosphorHi);
                        g.fillEllipse (x - 1.1f, y - 1.1f, 2.2f, 2.2f);
                    }
                    // decroissance de la reverberation
                    Path d;
                    const float dec = param ("glue_decay");
                    for (int i = 0; i <= 60; ++i)
                    {
                        const float t = (float) i / 60.0f;
                        const float y = r.getBottom() - 6.0f - (H - 24.0f) * std::exp (-t * 6.0f / std::max (0.3f, dec * 0.5f));
                        if (i == 0) d.startNewSubPath (r.getX() + W * t, y); else d.lineTo (r.getX() + W * t, y);
                    }
                    g.setColour (phosphor.withAlpha (0.4f));
                    drawDashedPath (g, d);
                    break;
                }
                default: // SPACE : goniometre et correlation
                {
                    label = String::fromUTF8 ("GONIOMÈTRE · CORRÉLATION");
                    const float corr = proc.spaceRack.correlation.load();
                    readout = (corr >= 0.0f ? "+" : String::fromUTF8 ("−")) + String (std::abs (corr), 2);
                    const float cx = r.getX() + W * 0.42f, cy = r.getCentreY() + 2.0f, s = H * 0.42f;
                    g.setColour (phosphor.withAlpha (0.35f));
                    drawDashed (g, { cx - s, cy - s, cx + s, cy + s });
                    drawDashed (g, { cx - s, cy + s, cx + s, cy - s });
                    const int w = proc.scopeL.write.load (std::memory_order_acquire);
                    for (int i = 0; i < 700; ++i)
                    {
                        const int idx = (w - 1 - i) & (ScopeRing::size - 1);
                        const float l = proc.scopeL.data[idx], rr = proc.scopeR.data[idx];
                        const float x = cx + (l - rr) * 0.7071f * s * 1.4f;
                        const float y = cy - (l + rr) * 0.7071f * s * 1.4f;
                        g.setColour (phosphorHi.withAlpha (0.55f));
                        g.fillRect (x, y, 1.3f, 1.3f);
                    }
                    // barre de correlation
                    const float bx = r.getRight() - 48.0f, by = r.getBottom() - 22.0f;
                    g.setColour (phosphor.withAlpha (0.5f));
                    g.drawHorizontalLine (roundToInt (by), bx, bx + 40.0f);
                    g.drawVerticalLine (roundToInt (bx + 20.0f), by - 3.0f, by + 3.0f);
                    Path c;
                    c.startNewSubPath (bx + 20.0f, by);
                    c.lineTo (bx + 20.0f + corr * 20.0f, by);
                    glowStroke (g, c, 2.2f, 5.0f);
                    break;
                }
            }
        }

        static void drawDashed (Graphics& g, Line<float> l)
        {
            const float dashes[] = { 3.0f, 3.0f };
            g.drawDashedLine (l, dashes, 2, 1.0f);
        }

        static void drawDashedPath (Graphics& g, const Path& p)
        {
            Path d;
            const float dashes[] = { 3.0f, 3.0f };
            PathStrokeType (1.0f).createDashedStroke (d, p, dashes, 2);
            g.fillPath (d);
        }

        static void drawScope (Graphics& g, Rectangle<float> r, const ScopeRing& ring, float gain)
        {
            const int w = ring.write.load (std::memory_order_acquire);
            const int N = 600;
            Path p;
            for (int i = 0; i < N; ++i)
            {
                const int idx = (w - N + i) & (ScopeRing::size - 1);
                const float x = r.getX() + r.getWidth() * (float) i / (N - 1);
                const float y = r.getCentreY() - jlimit (-1.0f, 1.0f, ring.data[idx] * gain * 1.8f) * (r.getHeight() * 0.5f - 8.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            glowStroke (g, p, 1.2f, 4.0f);
        }

        MechantProcessor& proc;
        int rack;
        float needle = 0.0f;
        String label, readout;
    };

    //==========================================================================================
    // Un rack complet : poignee, plaque, potards, touches, ecran
    class RackPanel : public Component
    {
    public:
        static constexpr int W = 1032, H = 98;

        RackPanel (MechantProcessor& p, int rackId) : proc (p), rack (rackId), screen (p, rackId)
        {
            setPaintingIsUnclipped (false);
            build();
            addAndMakeVisible (screen);

            inKey = std::make_unique<PushKey> ("IN");
            inKey->labelPx = 9.0f;
            addAndMakeVisible (*inKey);
            inAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, Params::onId (rack), *inKey);

            if (Params::hasAutoGain (rack))
            {
                autoKey = std::make_unique<PushKey> ("AUTO");
                autoKey->labelPx = 9.0f;
                autoKey->setTooltip (String::fromUTF8 ("Auto-gain : compense le changement de volume du module"));
                addAndMakeVisible (*autoKey);
                autoAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, Params::autoId (rack), *autoKey);
            }
            layout();
        }

        void setSlot (int s) { slot = s; repaint (0, 0, 42, H); }
        int getRack() const { return rack; }

        std::function<void (RackPanel&, const MouseEvent&)> onHandleDown, onHandleDrag, onHandleUp;

        void tick()
        {
            screen.tick();
            for (auto& k : keys)
                if (k.def.param == nullptr)
                    k.button->setToggleState (proc.sidechainConnected.load(), dontSendNotification);
        }

        void paint (Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            auto& im = Images::get();
            fillTexture (g, b, 4.0f, im.panel, 0.5f, Colour (0xffcfd2ce));
            bevel (g, b, 4.0f, 0.95f, 0.2f);

            // --- poignee
            const auto hs = Rectangle<float> (0, 0, 42, (float) H);
            {
                Graphics::ScopedSaveState s (g);
                Path clip; clip.addRoundedRectangle (b, 4.0f);
                g.reduceClipRegion (clip);
                fillTexture (g, hs, 0.0f, im.dark, 0.5f, Colour (0xff232527));
                g.setColour (Colours::white.withAlpha (0.1f));
                g.fillRect (hs.withLeft (41.0f));
                g.setGradientFill (ColourGradient::horizontal (Colours::black.withAlpha (0.45f), 42.0f, Colours::transparentBlack, 48.0f));
                g.fillRect (42.0f, 0.0f, 6.0f, (float) H);
                const auto col = rackColour[rack];
                g.setColour (col.withAlpha (0.35f));
                g.fillRect (0.0f, 0.0f, 6.0f, (float) H);
                g.setColour (col);
                g.fillRect (0.0f, 0.0f, 3.0f, (float) H);
            }
            glowText (g, String (slot + 1), Rectangle<float> (0, 16, 42, 20), font (Fonts::get().mono600, 17.0f), Justification::centred, phosphorTx);
            drawHandle (g, Rectangle<float> (15, 40, 12, 52));

            // --- plaque
            const float px = 42.0f + 13.0f;
            g.setColour (rackColour[rack]);
            g.fillRoundedRectangle (px, 13.0f, 9.0f, 9.0f, 2.0f);
            g.setFont (font (Fonts::get().mono600, 9.0f, 0.1f));
            g.setColour (inkSoft);
            g.drawText (code(), Rectangle<float> (px + 15.0f, 11.0f, 80.0f, 13.0f), Justification::centredLeft, false);
            g.setFont (font (Fonts::get().a800, 15.0f, 0.02f));
            g.setColour (Colours::white.withAlpha (0.75f));
            g.drawText (title(), Rectangle<float> (px, 27.0f, 120.0f, 18.0f), Justification::centredLeft, false);
            g.setColour (ink);
            g.drawText (title(), Rectangle<float> (px, 26.0f, 120.0f, 18.0f), Justification::centredLeft, false);
            g.setFont (font (Fonts::get().a600, 9.5f));
            g.setColour (inkSoft);
            g.drawText (subtitle(), Rectangle<float> (px, 44.0f, 120.0f, 13.0f), Justification::centredLeft, false);
            separator (g, 178.0f, 0.0f, (float) H);

            // --- potards : legendes gravees et valeurs sur Dymo
            for (auto& k : knobs)
            {
                if (k.def.sep) separator (g, k.sepX, 6.0f, (float) H - 6.0f);
                engraved (g, k.def.label, k.labelRect, font (Fonts::get().a700, 7.5f, 0.11f));
                dymo (g, k.def.fmt ? k.def.fmt (*k.param) : k.param->getCurrentValueAsText(), k.valueCentre, k.tilt);
            }

            // --- ecran : cadre
            const auto bezel = screenBezel();
            dropShadow (g, bezel, 7.0f, 0.6f);
            g.setGradientFill (ColourGradient (Colour (0xff4a4d50), bezel.getX(), bezel.getY(), Colour (0xff2a2d2f), bezel.getRight(), bezel.getBottom(), false));
            g.fillRoundedRectangle (bezel, 7.0f);
            g.setColour (Colours::white.withAlpha (0.25f));
            g.drawHorizontalLine (roundToInt (bezel.getY()) + 1, bezel.getX() + 6.0f, bezel.getRight() - 6.0f);

            screw (g, { (float) W - 11.0f, 14.0f }, 6.0f, 0.4f);
            screw (g, { (float) W - 11.0f, (float) H - 14.0f }, 6.0f, -0.9f);
        }

        void mouseDown (const MouseEvent& e) override { if (e.x < 42 && onHandleDown) onHandleDown (*this, e); }
        void mouseDrag (const MouseEvent& e) override { if (e.mouseDownPosition.x < 42 && onHandleDrag) onHandleDrag (*this, e); }
        void mouseUp (const MouseEvent& e) override   { if (e.mouseDownPosition.x < 42 && onHandleUp) onHandleUp (*this, e); }
        void mouseMove (const MouseEvent& e) override { setMouseCursor (e.x < 42 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor); }

    private:
        struct KnobItem
        {
            KnobDef def;
            std::unique_ptr<FilmKnob> knob;
            std::unique_ptr<APVTS::SliderAttachment> att;
            RangedAudioParameter* param = nullptr;
            int col = 50, img = 54;
            Rectangle<float> labelRect;
            Point<float> valueCentre;
            float tilt = 0.0f, sepX = 0.0f;
        };

        struct KeyItem
        {
            KeyDef def;
            std::unique_ptr<PushKey> button;
            std::unique_ptr<APVTS::ButtonAttachment> att;
        };

        static void separator (Graphics& g, float x, float y0, float y1)
        {
            g.setColour (Colours::black.withAlpha (0.16f));
            g.fillRect (x, y0, 1.0f, y1 - y0);
            g.setColour (Colours::white.withAlpha (0.55f));
            g.fillRect (x - 1.0f, y0, 1.0f, y1 - y0);
        }

        static void drawHandle (Graphics& g, Rectangle<float> r)
        {
            auto chrome = [] (Rectangle<float> rr)
            {
                ColourGradient cg = ColourGradient::horizontal (Colour (0xff55595c), rr.getX(), Colour (0xff6e7376), rr.getRight());
                cg.addColour (0.45, Colour (0xffc9cdcf));
                return cg;
            };
            const auto top = Rectangle<float> (r.getX() + 1, r.getY(), 10, 6), bot = Rectangle<float> (r.getX() + 1, r.getBottom() - 6, 10, 6);
            for (auto rr : { top, bot })
            {
                g.setColour (Colours::black.withAlpha (0.6f));
                g.fillRoundedRectangle (rr.translated (0, 1), 2.0f);
                g.setGradientFill (chrome (rr));
                g.fillRoundedRectangle (rr, 2.0f);
            }
            const auto bar = Rectangle<float> (r.getX() + 2, r.getY() + 3, 8, r.getHeight() - 6);
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (bar.translated (3, 3), 4.0f);
            ColourGradient cg = ColourGradient::horizontal (Colour (0xff5a5f62), bar.getX(), Colour (0xff6b7073), bar.getRight());
            cg.addColour (0.32, Colour (0xfff9fafa));
            cg.addColour (0.55, Colour (0xffb9bec1));
            cg.addColour (0.75, Colour (0xffeef0f1));
            g.setGradientFill (cg);
            g.fillRoundedRectangle (bar, 4.0f);
        }

        Rectangle<float> screenBezel() const { return { (float) W - 198.0f + 4.0f, 7.0f, 198.0f - 26.0f, (float) H - 14.0f }; }

        String code() const     { static const char* c[] = { "EQ-61", "CB-62", "PM-63", "ST-64", "GA-65", "HL-66", "SP-67" }; return c[rack]; }
        String title() const    { static const char* t[] = { "EQ", "COMPRESSOR", "SIDE CHAIN", "DRIVE", "SPICES", "HALO", "SPACE" }; return t[rack]; }
        String subtitle() const
        {
            static const char* s[] = { "égaliseur de console", "compresseur de bus", "pompe au tempo ou au kick", "huit couleurs de saturation",
                                       "stutter, anneau, bitcrush", "grains + réverbération", "image stéréo, basses mono" };
            return String::fromUTF8 (s[rack]);
        }

        void build()
        {
            using K = FilmKnob;
            auto choiceSuffix = [] (const char* suffix)
            {
                return [suffix] (RangedAudioParameter& p) { auto t = p.getCurrentValueAsText(); return t == "AUTO" || t == "SMASH" ? t : t + suffix; };
            };
            auto num = [] (int dec) { return [dec] (RangedAudioParameter& p) { return String (rawValue (p), dec); }; };
            auto signedNum = [] (RangedAudioParameter& p) { const float v = rawValue (p); return (v > 0.005f ? "+" : (v < -0.005f ? String::fromUTF8 ("−") : String())) + String (std::abs (v), 2); };

            std::vector<KnobDef> defs;
            std::vector<KeyDef> keyDefs;
            switch (rack)
            {
                case Params::eq:
                    defs = { { "HPF", "eq_hpf", K::grey, false, false, offBelow (10.05f) }, { "LOW", "eq_low_f", K::cap, false, true }, { "GAIN", "eq_low_g", K::grey, false, false, stripDb },
                             { "LO-MID", "eq_lm_f", K::cap, false, true }, { "GAIN", "eq_lm_g", K::grey, false, false, stripDb }, { "Q", "eq_lm_q", K::grey, false, false, num (1) },
                             { "HI-MID", "eq_hm_f", K::cap, false, true }, { "GAIN", "eq_hm_g", K::grey, false, false, stripDb }, { "Q", "eq_hm_q", K::grey, false, false, num (1) },
                             { "AIR", "eq_air_f", K::cap, false, true }, { "GAIN", "eq_air_g", K::grey, false, false, stripDb } };
                    break;
                case Params::comp:
                    defs = { { "THRESH", "comp_thresh", K::cap, true }, { "RATIO", "comp_ratio", K::grey, false, false, choiceSuffix (":1") },
                             { "ATTACK", "comp_attack", K::grey, false, false, choiceSuffix (" ms") }, { "RELEASE", "comp_release", K::grey, false, false, choiceSuffix (" s") },
                             { "SC HPF", "comp_schpf", K::grey, false, true, offBelow (21.0f) }, { "MAKEUP", "comp_makeup" }, { "MIX", "comp_mix", K::cap } };
                    break;
                case Params::duck:
                    defs = { { "SOURCE", "duck_source" }, { "RATE", "duck_rate" }, { "DEPTH", "duck_depth", K::cap, true },
                             { "ATTACK", "duck_attack" }, { "RELEASE", "duck_release" }, { "CURVE", "duck_curve", K::grey, false, false, num (1) },
                             { "EXT THR", "duck_thresh", K::grey, false, true } };
                    keyDefs = { { "LOWS ONLY", "duck_lowonly" }, { "SC IN", nullptr } };
                    break;
                case Params::drive:
                    defs = { { "MODE", "drive_mode" }, { "DRIVE", "drive_amount", K::cap, true }, { "BIAS", "drive_bias" }, { "TONE", "drive_tone", K::grey, false, false, signedNum },
                             { "LO CUT", "drive_lowcut", K::grey, false, true, offBelow (11.0f) }, { "HI CUT", "drive_hicut", K::grey, false, false, offAbove (21000.0f) }, { "MIX", "drive_mix", K::cap }, { "TRIM", "drive_trim" } };
                    keyDefs = { { "THUMP", "drive_thump" }, { "PUNISH", "drive_punish" } };
                    break;
                case Params::glitch:
                    defs = { { "STUTTER", "glitch_prob", K::cap, true }, { "DIV", "glitch_div" }, { "CHAOS", "glitch_chaos" },
                             { "RING", "glitch_ring", K::grey, false, true }, { "RING F", "glitch_ringf" }, { "CRUSH", "glitch_crush" },
                             { "HAZE", "glitch_haze", K::grey, false, true }, { "DECAY", "glitch_decay" }, { "MIX", "glitch_mix", K::cap } };
                    break;
                case Params::glue:
                    defs = { { "BLEND", "glue_blend", K::cap, true }, { "GRAIN", "glue_grain" }, { "DENSITY", "glue_density" }, { "SPRAY", "glue_spray" },
                             { "PITCH", "glue_pitch" }, { "SIZE", "glue_size", K::grey, false, true }, { "DECAY", "glue_decay" }, { "DAMP", "glue_damp" },
                             { "DUCK", "glue_duck", K::cap } };
                    keyDefs = { { "FREEZE", "glue_freeze" } };
                    break;
                default:
                    defs = { { "MONO <", "space_monofreq", K::cap, true }, { "WIDTH", "space_width", K::cap },
                             { "SIDE AIR", "space_sideair", K::grey, false, true }, { "AIR FREQ", "space_airfreq" },
                             { "DEPTH", "space_depth", K::grey, false, true }, { "BALANCE", "space_balance" } };
                    keyDefs = { { "MONO BASS", "space_monobass" }, { "MONO CHECK", "space_monocheck" } };
                    break;
            }

            int tiltSeed = rack * 3 + 1;
            for (auto& d : defs)
            {
                KnobItem k;
                k.def = d;
                k.param = proc.apvts.getParameter (d.param);
                jassert (k.param != nullptr);
                k.img = d.big ? 64 : (d.kind == FilmKnob::cap ? 58 : 54);
                k.col = d.big ? 58 : (d.kind == FilmKnob::cap ? 52 : 50);
                k.knob = std::make_unique<FilmKnob> (d.kind, k.img);
                k.knob->setTooltip (k.param->getName (64));
                addAndMakeVisible (*k.knob);
                k.att = std::make_unique<APVTS::SliderAttachment> (proc.apvts, d.param, *k.knob);
                if (auto* c = dynamic_cast<AudioParameterChoice*> (k.param))
                    k.knob->setRange (0.0, (double) (c->choices.size() - 1), 1.0);
                k.knob->setDoubleClickReturnValue (true, k.param->convertFrom0to1 (k.param->getDefaultValue()));
                tiltSeed = (tiltSeed * 7 + 3) % 11;
                k.tilt = (float) (tiltSeed - 5) * 0.16f;
                knobs.push_back (std::move (k));
            }
            for (auto& kn : knobs)
            {
                auto* self = this;
                kn.knob->onValueChange = [self] { self->repaint(); };
            }

            for (auto& d : keyDefs)
            {
                KeyItem k;
                k.def = d;
                k.button = std::make_unique<PushKey> (d.label);
                addAndMakeVisible (*k.button);
                if (d.param != nullptr)
                    k.att = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, d.param, *k.button);
                else
                {
                    k.button->setClickingTogglesState (false);
                    k.button->setInterceptsMouseClicks (false, false);
                    k.button->setTooltip ("Sidechain externe connecte");
                }
                keys.push_back (std::move (k));
            }
        }

        void layout()
        {
            // plaque : IN et AUTO en bas
            const int py = H - 10 - 20;
            inKey->setBounds (55, py, inKey->idealWidth(), 20);
            if (autoKey) autoKey->setBounds (55 + inKey->idealWidth() + 12, py, autoKey->idealWidth(), 20);

            // rang de potards : la place libre est repartie entre les colonnes
            const float rowX = 178.0f + 6.0f, rowW = 656.0f - 10.0f;
            int keysW = 0;
            for (auto& k : keys) keysW = std::max (keysW, k.button->idealWidth());
            if (keysW > 0) keysW += 10;
            int used = 0, seps = 0;
            for (auto& k : knobs) { used += k.col; seps += k.def.sep ? 1 : 0; }
            const int nGaps = (int) knobs.size() - 1 + seps;
            const float gap = jlimit (4.0f, 22.0f, std::floor ((rowW - 8.0f - (float) used - (float) keysW) / (float) std::max (1, nGaps)));

            const float colH = 11.0f + 3.0f + 44.0f + 3.0f + 12.0f;
            const float top = std::round (((float) H - colH) * 0.5f);
            float x = rowX;
            for (auto& k : knobs)
            {
                if (&k != &knobs.front()) x += gap;
                if (k.def.sep) { k.sepX = std::round (x); x += 1.0f + gap; }
                const float cx = x + (float) k.col * 0.5f;
                k.labelRect = { x - 6.0f, top, (float) k.col + 12.0f, 11.0f };
                const float boxCy = top + 14.0f + 22.0f;
                k.knob->setBounds (Rectangle<int> (k.img, k.img).withCentre ({ roundToInt (cx), roundToInt (boxCy) }));
                k.valueCentre = { cx, top + 14.0f + 44.0f + 3.0f + 6.0f };
                x += (float) k.col;
            }

            // touches, empilees a droite du rang
            const int kx = roundToInt (rowX + rowW) - keysW + 10;
            const int n = (int) keys.size();
            const int stackH = n * 20 + (n - 1) * 12;
            int ky = (H - stackH) / 2;
            for (auto& k : keys)
            {
                k.button->setBounds (kx, ky, k.button->idealWidth(), 20);
                ky += 32;
            }

            const auto sb = screenBezel().reduced (4.0f).toNearestInt();
            screen.setBounds (sb);
        }

        MechantProcessor& proc;
        int rack, slot = 0;
        CrtScreen screen;
        std::vector<KnobItem> knobs;
        std::vector<KeyItem> keys;
        std::unique_ptr<PushKey> inKey, autoKey;
        std::unique_ptr<APVTS::ButtonAttachment> inAtt, autoAtt;
    };
}
