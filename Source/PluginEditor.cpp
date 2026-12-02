#include "PluginEditor.h"

using namespace juce;

namespace Ui
{
    static String minusSign (float v, int dec)
    {
        return (v < 0.0f ? String::fromUTF8 ("−") : String()) + String (std::abs (v), dec);
    }

    //==========================================================================================
    // PatchBay
    int PatchBay::jackAt (Point<float> p, bool& isOut) const
    {
        for (int node = 0; node < 9; ++node)
        {
            const float x = nodeX (node);
            if (node != 8 && p.getDistanceFrom ({ x, yOut }) < 10.0f) { isOut = true; return node; }
            if (node != 0 && p.getDistanceFrom ({ x, yIn }) < 10.0f)  { isOut = false; return node; }
        }
        return -1;
    }

    void PatchBay::drawCable (Graphics& g, Point<float> a, Point<float> b, Colour c) const
    {
        // le cable pend sous ses deux fiches
        const float sag = jmin (30.0f, 14.0f + std::abs (b.x - a.x) * 0.1f);
        const float low = jmin ((float) getHeight() - 5.0f, jmax (a.y, b.y) + sag);
        Path p;
        p.startNewSubPath (a);
        p.cubicTo (a.x, low, b.x, low, b.x, b.y);

        g.setColour (Colours::black.withAlpha (0.5f));
        g.strokePath (p, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (1.0f, 2.5f));
        g.setColour (c.darker (0.6f));
        g.strokePath (p, PathStrokeType (4.4f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.45f));
        g.strokePath (p, PathStrokeType (1.0f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (-0.8f, -1.0f));

        // fiches
        for (auto pt : { a, b })
        {
            const auto plug = Rectangle<float> (8.0f, 11.0f).withCentre (pt);
            g.setColour (Colour (0xff151617));
            g.fillRoundedRectangle (plug, 2.0f);
            g.setColour (Colour (0xff3b3f42));
            g.drawRoundedRectangle (plug, 2.0f, 0.8f);
        }
    }

    void PatchBay::paint (Graphics& g)
    {
        const auto b = getLocalBounds().toFloat();
        // fond : tole noire striee, en creux
        g.setGradientFill (ColourGradient::vertical (Colour (0xff2b2e30), 0.0f, Colour (0xff18191b), b.getHeight()));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (Colours::white.withAlpha (0.025f));
        for (float x = 0.0f; x < b.getWidth(); x += 3.0f) g.fillRect (x, 0.0f, 1.0f, b.getHeight());
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (Colours::black.withAlpha (0.22f - 0.05f * (float) i));
            g.drawRoundedRectangle (b.reduced ((float) i + 0.5f), 6.0f, 1.0f);
        }
        g.setColour (Colours::white.withAlpha (0.8f));
        g.drawHorizontalLine (getHeight() - 1, 6.0f, b.getWidth() - 6.0f);

        g.setFont (font (Fonts::get().mono500, 8.0f, 0.16f));
        g.setColour (Colour (0xffc8cbc7));
        g.drawText ("PATCH", Rectangle<float> (9, 5, 80, 11), Justification::centredLeft, false);
        g.setFont (font (Fonts::get().mono500, 7.5f, 0.06f));
        g.setColour (Colour (0xff7d8285));
        g.drawText (String::fromUTF8 ("tirer un câble pour réordonner"), Rectangle<float> (120, 5, b.getWidth() - 129, 11), Justification::centredRight, false);

        // reperes des rangees
        g.setColour (Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) yIn, 10.0f, b.getWidth() - 10.0f);
        g.drawHorizontalLine ((int) yOut, 10.0f, b.getWidth() - 10.0f);
        g.setFont (font (Fonts::get().mono500, 6.0f, 0.1f));
        g.setColour (Colour (0xff7d8285));
        g.drawText ("IN", Rectangle<float> (b.getWidth() - 14, yIn - 14, 12, 8), Justification::centredRight, false);
        g.drawText ("OUT", Rectangle<float> (b.getWidth() - 16, yOut - 14, 14, 8), Justification::centredRight, false);

        static const char* names[] = { "INPUT", "EQ", "COMP", "S.CHAIN", "DRIVE", "SPICES", "HALO", "SPACE", "OUTPUT" };
        g.setFont (font (Fonts::get().mono600, 6.5f, 0.02f));
        for (int node = 0; node < 9; ++node)
        {
            const float x = nodeX (node);
            g.setColour (node == 0 || node == 8 ? Colour (0xffd9dcd8) : rackColour[node - 1].brighter (0.25f));
            g.drawText (names[node], Rectangle<float> (x - 18, 24, 36, 9), Justification::centred, false);

            for (int row = 0; row < 2; ++row)
            {
                if ((row == 0 && node == 0) || (row == 1 && node == 8)) continue;
                const Point<float> c (x, row == 0 ? yIn : yOut);
                const float s = 0.72f;
                g.setColour (Colours::black.withAlpha (0.6f));
                g.fillEllipse (Rectangle<float> (19 * s, 19 * s).withCentre (c.translated (0.6f, 1.6f)));
                ColourGradient nut (Colour (0xfff3f4f4), c.x - 3, c.y - 4, Colour (0xff595e61), c.x + 5, c.y + 6, true);
                nut.addColour (0.5, Colour (0xffaeb3b6));
                g.setGradientFill (nut);
                g.fillEllipse (Rectangle<float> (18 * s, 18 * s).withCentre (c));
                g.setColour (Colours::black.withAlpha (0.35f));
                g.drawEllipse (Rectangle<float> (13.2f * s, 13.2f * s).withCentre (c), 0.8f);
                g.setColour (Colour (0xff030303));
                g.fillEllipse (Rectangle<float> (8.8f * s, 8.8f * s).withCentre (c));
            }
        }

        // cables : INPUT -> modules dans l'ordre -> OUTPUT
        const auto order = proc.getOrder();
        int prev = 0;
        for (int i = 0; i <= Params::numRacks; ++i)
        {
            const int next = i < Params::numRacks ? order[(size_t) i] + 1 : 8;
            if (! (dragFrom >= 0 && ((dragFromOut && prev == dragFrom) || (! dragFromOut && next == dragFrom))))
                drawCable (g, { nodeX (prev), yOut }, { nodeX (next), yIn }, next == 8 ? Colour (0xffd9dcd8) : rackColour[next - 1]);
            prev = next;
        }
        if (dragFrom >= 0)
        {
            const Point<float> fixed (nodeX (dragFrom), dragFromOut ? yOut : yIn);
            const Colour c = dragFrom == 0 || dragFrom == 8 ? Colour (0xffd9dcd8) : rackColour[dragFrom - 1];
            if (dragFromOut) drawCable (g, fixed, dragPos, c); else drawCable (g, dragPos, fixed, c);
        }
    }

    void PatchBay::mouseDown (const MouseEvent& e)
    {
        bool out = true;
        dragFrom = jackAt (e.position, out);
        dragFromOut = out;
        dragPos = e.position;
        repaint();
    }

    void PatchBay::mouseDrag (const MouseEvent& e)
    {
        if (dragFrom < 0) return;
        dragPos = e.position;
        repaint();
    }

    void PatchBay::mouseUp (const MouseEvent& e)
    {
        if (dragFrom >= 0)
        {
            bool out = true;
            const int target = jackAt (e.position, out);
            int from = -1, to = -1;                   // cable de la sortie de "from" vers l'entree de "to"
            if (target >= 0 && target != dragFrom && out != dragFromOut)
            {
                from = dragFromOut ? dragFrom : target;
                to = dragFromOut ? target : dragFrom;
            }
            if (from >= 0 && to >= 0)
            {
                auto o = proc.getOrder();
                std::vector<int> v (o.begin(), o.end());
                if (to == 8)                                     // un module branche sur OUTPUT passe en dernier
                {
                    v.erase (std::find (v.begin(), v.end(), from - 1));
                    v.push_back (from - 1);
                }
                else
                {
                    const int moving = to - 1;
                    v.erase (std::find (v.begin(), v.end(), moving));
                    if (from == 0) v.insert (v.begin(), moving);
                    else v.insert (std::find (v.begin(), v.end(), from - 1) + 1, moving);
                }
                std::array<int, Params::numRacks> n {};
                for (int i = 0; i < Params::numRacks; ++i) n[(size_t) i] = v[(size_t) i];
                proc.setOrder (n);
                if (onOrderChanged) onOrderChanged();
            }
        }
        dragFrom = -1;
        repaint();
    }

    //==========================================================================================
    // LufsPanel
    void LufsPanel::paint (Graphics& g)
    {
        const auto b = getLocalBounds().toFloat();
        dropShadow (g, b, 10.0f, 0.5f);
        ColourGradient bez (Colour (0xff46494c), b.getX(), b.getY(), Colour (0xff2a2d2f), b.getRight(), b.getBottom(), false);
        bez.addColour (0.55, Colour (0xff1d1f20));
        g.setGradientFill (bez);
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawHorizontalLine (1, 10.0f, b.getWidth() - 10.0f);

        const auto s = screenArea();
        crtBackground (g, s, 6.0f);
        auto in = s.reduced (10.0f, 8.0f);
        auto left = in.removeFromLeft (108.0f);
        in.removeFromLeft (8.0f);

        auto& L = proc.loudness;
        const float I = L.integrated.load();
        g.setFont (font (Fonts::get().mono500, 8.5f, 0.12f));
        g.setColour (phosphor.withAlpha (0.75f));
        g.drawText (String::fromUTF8 ("INTÉGRÉ · LUFS"), left.withHeight (11.0f), Justification::centredLeft, false);
        numberArea = Rectangle<float> (left.getX(), left.getY() + 14.0f, left.getWidth(), 38.0f);
        glowText (g, I > -70.0f ? minusSign (I, 1) : String ("--.-"), numberArea, font (Fonts::get().mono500, 34.0f), Justification::centredLeft, phosphorTx);

        struct Stat { const char* k; float v; bool lu; bool warn; };
        const float tp = L.truePeakDb.load();
        const Stat stats[] = { { "MOMENTANÉ", L.momentary.load(), false, false }, { "COURT TERME", L.shortTerm.load(), false, false },
                               { "LRA", L.lra.load(), true, false }, { "TRUE PEAK", tp, false, tp > -1.0f } };
        for (int i = 0; i < 4; ++i)
        {
            const float x = left.getX() + (float) (i % 2) * 57.0f;
            const float y = left.getBottom() - 46.0f + (float) (i / 2) * 24.0f;
            g.setFont (font (Fonts::get().mono500, 7.0f, 0.06f));
            g.setColour (phosphor.withAlpha (0.6f));
            g.drawText (String::fromUTF8 (stats[i].k), Rectangle<float> (x, y, 60, 9), Justification::centredLeft, false);
            const float v = stats[i].v;
            String t = stats[i].lu ? String (v, 1) + " LU" : (v > -70.0f ? minusSign (v, 1) : String ("--.-"));
            glowText (g, t, Rectangle<float> (x, y + 9.0f, 60, 13), font (Fonts::get().mono600, 11.5f), Justification::centredLeft,
                      stats[i].warn ? Colour (0xfff2c14e) : phosphorTx);
        }

        // court terme sur 60 s
        const auto gr = in;
        const float top = -3.0f, bottom = -27.0f;
        auto yOf = [&] (float l) { return gr.getY() + 6.0f + (top - jlimit (bottom, top, l)) / (top - bottom) * (gr.getHeight() - 16.0f); };
        g.setColour (phosphor.withAlpha (0.13f));
        for (float l : { -6.0f, -9.0f, -12.0f, -15.0f, -18.0f, -21.0f, -24.0f })
            g.drawHorizontalLine (roundToInt (yOf (l)), gr.getX(), gr.getRight());

        const int tIdx = (int) proc.apvts.getRawParameterValue ("lufs_target")->load();
        const float target = Params::lufsTarget (tIdx);
        g.setColour (amber);
        const float dashes[] = { 4.0f, 3.0f };
        g.drawDashedLine ({ gr.getX(), yOf (target), gr.getRight(), yOf (target) }, dashes, 2, 1.0f);

        Path p;
        bool started = false;
        const int pos = L.seriesPos.load (std::memory_order_acquire);
        for (int i = 0; i < LoudnessMeter::seriesLen; ++i)
        {
            const float v = L.shortSeries[(size_t) ((pos + i) % LoudnessMeter::seriesLen)];
            const float x = gr.getX() + gr.getWidth() * (float) i / (LoudnessMeter::seriesLen - 1);
            if (v < -70.0f) { started = false; continue; }
            if (! started) { p.startNewSubPath (x, yOf (v)); started = true; }
            else p.lineTo (x, yOf (v));
        }
        glowStroke (g, p, 1.4f, 5.0f);

        g.setFont (font (Fonts::get().mono500, 8.0f));
        g.setColour (amber);
        targetArea = Rectangle<float> (gr.getRight() - 90.0f, gr.getY() - 2.0f, 90.0f, 11.0f);
        g.drawText (String ("CIBLE ") + minusSign (target, 0) + "  " + Params::lufsTargetNames[tIdx].fromFirstOccurrenceOf (" ", false, false),
                    targetArea, Justification::centredRight, false);
        g.setFont (font (Fonts::get().mono500, 7.5f));
        g.setColour (phosphor.withAlpha (0.6f));
        g.drawText (String::fromUTF8 ("COURT TERME · 60 s"), Rectangle<float> (gr.getX() + 2.0f, gr.getBottom() - 9.0f, 120, 9), Justification::centredLeft, false);
        g.drawText ("clic : remise a zero", Rectangle<float> (gr.getRight() - 120.0f, gr.getBottom() - 9.0f, 120, 9), Justification::centredRight, false);

        crtGlass (g, s, 6.0f);
    }

    void LufsPanel::mouseUp (const MouseEvent& e)
    {
        if (targetArea.expanded (4.0f).contains (e.position))
        {
            auto* p = proc.apvts.getParameter ("lufs_target");
            const int n = (int) Params::lufsTargetNames.size();
            const int cur = (int) proc.apvts.getRawParameterValue ("lufs_target")->load();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) ((cur + 1) % n)));
        }
        else
            proc.loudness.requestReset();
        repaint();
    }

    //==========================================================================================
    // OutputPanel
    OutputPanel::OutputPanel (MechantProcessor& p) : proc (p)
    {
        auto add = [this] (const char* label, const char* param, FilmKnob::Kind kind, std::function<String (RangedAudioParameter&)> fmt = nullptr)
        {
            auto it = std::make_unique<Item>();
            it->label = label; it->param = param; it->kind = kind; it->fmt = std::move (fmt);
            it->prm = proc.apvts.getParameter (param);
            it->knob = std::make_unique<FilmKnob> (kind, kind == FilmKnob::metal ? 64 : 54);
            it->knob->setTooltip (it->prm->getName (64));
            addAndMakeVisible (*it->knob);
            it->att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, param, *it->knob);
            if (auto* c = dynamic_cast<AudioParameterChoice*> (it->prm))
                it->knob->setRange (0.0, (double) (c->choices.size() - 1), 1.0);
            it->knob->setDoubleClickReturnValue (true, it->prm->convertFrom0to1 (it->prm->getDefaultValue()));
            it->knob->onValueChange = [this] { repaint(); };
            it->tilt = ((float) (items.size() % 3) - 1.0f) * 0.5f;
            items.push_back (std::move (it));
        };
        add ("INPUT", "in_gain", FilmKnob::grey);
        add ("MODEL", "analog_model", FilmKnob::grey);
        add ("AMOUNT", "analog_drive", FilmKnob::grey);
        add ("AUTO GAIN", "autogain", FilmKnob::grey);
        add ("CEILING", "ceiling", FilmKnob::grey);
        add ("OUTPUT", "out_gain", FilmKnob::metal);

        analogKey.labelPx = 9.0f;
        clipKey.labelPx = 9.0f;
        analogKey.setTooltip (String::fromUTF8 ("Étage analogique de sortie : transformateur, VCA ou bande"));
        clipKey.setTooltip (String::fromUTF8 ("Écrêteur doux sous le plafond, suréchantillonné x8"));
        addAndMakeVisible (analogKey);
        addAndMakeVisible (clipKey);
        analogAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "analog_on", analogKey);
        clipAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "clip_on", clipKey);
    }

    void OutputPanel::resized()
    {
        // [libelle] INPUT | ANALOG MODEL AMOUNT | AUTO GAIN | CEILING OUTPUT CLIP ............ TRUE PEAK
        float x = 80.0f;
        const float cy = (float) getHeight() * 0.5f;
        auto place = [&] (Item& it)
        {
            const int s = it.knob->size;
            it.knob->setBounds (Rectangle<int> (s, s).withCentre ({ roundToInt (x + 24.0f), roundToInt (cy) }));
            it.textArea = { x + 50.0f, cy - 15.0f, 54.0f, 30.0f };
            x += 102.0f;
        };
        place (*items[0]);
        analogKey.setBounds (roundToInt (x), roundToInt (cy) - 10, analogKey.idealWidth(), 20);
        x += (float) analogKey.idealWidth() + 8.0f;
        place (*items[1]);
        place (*items[2]);
        place (*items[3]);
        place (*items[4]);
        place (*items[5]);
        clipKey.setBounds (roundToInt (x), roundToInt (cy) - 10, clipKey.idealWidth(), 20);
        tpArea = { (float) getWidth() - 146.0f, cy - 12.0f, 130.0f, 24.0f };
    }

    void OutputPanel::paint (Graphics& g)
    {
        const auto b = getLocalBounds().toFloat();
        fillTexture (g, b, 6.0f, Images::get().panel, 0.5f, Colour (0xffcfd2ce));
        bevel (g, b, 6.0f, 0.9f, 0.18f);

        const auto f = font (Fonts::get().a700, 8.0f, 0.16f);
        engraved (g, "SECTION", Rectangle<float> (20, b.getCentreY() - 11.0f, 64, 10), f, Justification::centredLeft);
        engraved (g, "DE SORTIE", Rectangle<float> (20, b.getCentreY() + 1.0f, 64, 10), f, Justification::centredLeft);

        for (auto& it : items)
        {
            engraved (g, it->label, it->textArea.withHeight (11.0f), font (Fonts::get().a700, 8.0f, 0.11f), Justification::centredLeft);
            const String v = it->prm->getCurrentValueAsText();
            const auto db = dymoBounds (v, {});
            dymo (g, v, { it->textArea.getX() + db.getWidth() * 0.5f, it->textArea.getY() + 22.0f }, it->tilt);
        }

        // true peak (depuis la derniere remise a zero du sonometre)
        const float tp = proc.loudness.truePeakDb.load();
        engraved (g, "TRUE PEAK", tpArea.withWidth (60.0f), font (Fonts::get().a700, 8.0f, 0.14f), Justification::centredLeft);
        auto lcd = tpArea.withLeft (tpArea.getX() + 62.0f);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.fillRoundedRectangle (lcd.translated (0, 1), 3.0f);
        g.setColour (Colour (0xff07100b));
        g.fillRoundedRectangle (lcd, 3.0f);
        g.setColour (Colours::black.withAlpha (0.9f));
        g.drawRoundedRectangle (lcd.reduced (0.5f), 3.0f, 1.0f);
        const bool hot = tp > -1.0f;
        glowText (g, (tp > -70.0f ? minusSign (tp, 1) : String ("--.-")) + " dBTP", lcd, font (Fonts::get().mono600, 11.0f), Justification::centred,
                  hot ? Colour (0xfff2c14e) : phosphorHi);
    }

    void OutputPanel::tick() { repaint (tpArea.expanded (4.0f).toNearestInt()); }

    //==========================================================================================
    // Board
    Board::Board (MechantProcessor& p) : proc (p), patch (p), lufs (p), output (p)
    {
        addAndMakeVisible (patch);
        addAndMakeVisible (lufs);
        addAndMakeVisible (output);
        for (int r = 0; r < Params::numRacks; ++r)
        {
            racks[r] = std::make_unique<RackPanel> (proc, r);
            auto& rp = *racks[r];
            rp.onHandleDown = [this] (RackPanel& panel, const MouseEvent&)
            {
                dragging = &panel;
                dragStartY = panel.getY();
                panel.toFront (false);
            };
            rp.onHandleDrag = [this] (RackPanel& panel, const MouseEvent& e)
            {
                if (dragging != &panel) return;
                const int y = jlimit (slotBounds (0).getY(), slotBounds (Params::numRacks - 1).getY(), dragStartY + e.getDistanceFromDragStartY());
                panel.setTopLeftPosition (34, y);
                const int target = jlimit (0, Params::numRacks - 1, roundToInt ((float) (y - slotBounds (0).getY()) / 106.0f));
                auto o = proc.getOrder();
                std::vector<int> v (o.begin(), o.end());
                const int cur = (int) (std::find (v.begin(), v.end(), panel.getRack()) - v.begin());
                if (cur != target)
                {
                    v.erase (v.begin() + cur);
                    v.insert (v.begin() + target, panel.getRack());
                    for (int i = 0; i < Params::numRacks; ++i) o[(size_t) i] = v[(size_t) i];
                    proc.setOrder (o);
                    placeRacks (true);
                    patch.repaint();
                }
            };
            rp.onHandleUp = [this] (RackPanel&, const MouseEvent&)
            {
                dragging = nullptr;
                placeRacks (true);
            };
            addAndMakeVisible (rp);
        }
        patch.onOrderChanged = [this] { placeRacks (true); };
        shownOrder = proc.getOrder();
        setSize (W, H);
        startTimerHz (30);
    }

    void Board::resized()
    {
        patch.setBounds (34 + 20 + 200 + 14, 14 + 6, 340, 128);
        lufs.setBounds (patch.getRight() + 14, 14 + 6, 34 + RackPanel::W - 14 - (patch.getRight() + 14), 128);
        output.setBounds (34, 904, RackPanel::W, 62);
        placeRacks (false);
    }

    void Board::placeRacks (bool animate)
    {
        shownOrder = proc.getOrder();
        auto& anim = Desktop::getInstance().getAnimator();
        for (int s = 0; s < Params::numRacks; ++s)
        {
            auto& rp = *racks[shownOrder[(size_t) s]];
            rp.setSlot (s);
            if (&rp == dragging) continue;
            if (animate) anim.animateComponent (&rp, slotBounds (s), 1.0f, 160, false, 0.4, 0.6);
            else rp.setBounds (slotBounds (s));
        }
    }

    void Board::timerCallback()
    {
        if (proc.getOrder() != shownOrder && dragging == nullptr)
        {
            placeRacks (true);
            patch.repaint();
        }
        for (auto& r : racks) r->tick();
        lufs.repaint();
        output.tick();
    }

    void Board::paint (Graphics& g)
    {
        // fond : atelier sombre
        ColourGradient bg (Colour (0xff3a3e41), W * 0.3f, 0.0f, Colour (0xff0e0f10), W * 0.9f, H * 1.1f, true);
        bg.addColour (0.55, Colour (0xff1d2022));
        g.setGradientFill (bg);
        g.fillAll();

        // rails brosses
        auto& im = Images::get();
        for (int side = 0; side < 2; ++side)
        {
            const Rectangle<float> rail (side == 0 ? 0.0f : (float) W - 24.0f, 0.0f, 24.0f, (float) H);
            fillTexture (g, rail, 0.0f, im.brushed, 1.0f, Colour (0xffc4c7c8));
            g.setGradientFill (ColourGradient::horizontal (Colours::white.withAlpha (side == 0 ? 0.3f : 0.0f), rail.getX(),
                                                           Colours::black.withAlpha (side == 0 ? 0.35f : 0.3f), rail.getRight()));
            g.fillRect (rail);
            if (side == 1)
            {
                g.setGradientFill (ColourGradient::horizontal (Colours::black.withAlpha (0.35f), rail.getX(), Colours::white.withAlpha (0.25f), rail.getRight()));
                g.fillRect (rail);
            }
            int i = 0;
            for (int y : { 40, 175, 310, 445, 580, 715, 850 })
                screw (g, { rail.getCentreX(), (float) y + 7.0f }, 6.0f, (float) ((i++ * 37 + side * 71) % 180) * MathConstants<float>::pi / 180.0f);
        }

        // ombres des panneaux
        const Rectangle<float> header (34, 14, (float) RackPanel::W, 140);
        dropShadow (g, header, 6.0f);
        for (auto& r : racks) dropShadow (g, r->getBounds().toFloat(), 4.0f, 0.9f);
        dropShadow (g, output.getBounds().toFloat(), 6.0f);

        // en-tete
        fillTexture (g, header, 6.0f, im.panel, 0.5f, Colour (0xffcfd2ce));
        bevel (g, header, 6.0f);

        auto& F = Fonts::get();
        const float bx = 54.0f, top = 27.0f;
        ColourGradient led (Colour (0xff5be08f), bx + 4, top + 3, Colour (0xff126b3a), bx + 12, top + 12, true);
        led.addColour (0.6, Colour (0xff1f9d57));
        g.setGradientFill (led);
        g.fillRoundedRectangle (bx, top, 12.0f, 12.0f, 2.0f);
        g.setFont (font (F.mono500, 9.5f, 0.16f));
        g.setColour (inkSoft);
        g.drawText (String::fromUTF8 ("MODÈLE MM-65"), Rectangle<float> (bx + 20, top - 1, 170, 14), Justification::centredLeft, false);

        // titre : la taille s'ajuste pour tenir dans la colonne
        float px = 29.0f;
        while (px > 18.0f && GlyphArrangement::getStringWidth (font (F.a800x, px), String::fromUTF8 ("MÉCHANT")) > 196.0f) px -= 0.5f;
        const auto tf = font (F.a800x, px);
        for (int line = 0; line < 2; ++line)
        {
            const String t = line == 0 ? String::fromUTF8 ("MÉCHANT") : String ("MASTER");
            const Rectangle<float> r (bx, top + 17.0f + (float) line * px * 0.98f, 200.0f, px * 1.05f);
            g.setFont (tf);
            g.setColour (Colours::white.withAlpha (0.75f));
            g.drawText (t, r.translated (0, 1), Justification::centredLeft, false);
            g.setColour (Colours::black.withAlpha (0.15f));
            g.drawText (t, r.translated (0, -1), Justification::centredLeft, false);
            g.setColour (ink);
            g.drawText (t, r, Justification::centredLeft, false);
        }
        const float after = top + 17.0f + 2.0f * px * 0.98f + 4.0f;
        engraved (g, String::fromUTF8 ("by Méchant Humain"), Rectangle<float> (bx, after, 200, 15), font (F.a600i, 11.5f, 0.03f), Justification::centredLeft);
        g.setFont (font (F.mono500, 9.0f, 0.1f));
        g.setColour (inkSoft);
        g.drawText (String::fromUTF8 ("LABORATOIRE DE FINITION STÉRÉO"), Rectangle<float> (bx, after + 18.0f, 210, 12), Justification::centredLeft, false);
    }

    void Board::paintOverChildren (Graphics& g)
    {
        // lumiere chaude du studio (en haut a gauche) et vignettage
        ColourGradient warm (Colour (0xffffe8be).withAlpha (0.07f), W * 0.25f, H * 0.05f, Colours::transparentWhite, W * 0.8f, H * 0.7f, true);
        g.setGradientFill (warm);
        g.fillAll();
        ColourGradient vig (Colours::transparentBlack, W * 0.5f, H * 0.5f, Colours::black.withAlpha (0.24f), 0.0f, 0.0f, true);
        vig.addColour (0.62, Colours::transparentBlack);
        g.setGradientFill (vig);
        g.fillAll();
    }
}

//==============================================================================
MechantEditor::MechantEditor (MechantProcessor& p)
    : AudioProcessorEditor (&p), proc (p), board (p)
{
    addAndMakeVisible (board);
    const double ratio = (double) Ui::Board::W / Ui::Board::H;
    constrainer.setFixedAspectRatio (ratio);
    constrainer.setSizeLimits (roundToInt (Ui::Board::W * 0.55), roundToInt (Ui::Board::H * 0.55),
                               roundToInt (Ui::Board::W * 1.5), roundToInt (Ui::Board::H * 1.5));
    setConstrainer (&constrainer);
    setResizable (true, true);
    const double scale = (double) proc.apvts.state.getProperty ("uiScale", 0.82);
    setSize (roundToInt (Ui::Board::W * scale), roundToInt (Ui::Board::H * scale));
}

void MechantEditor::resized()
{
    const float scale = (float) getWidth() / (float) Ui::Board::W;
    board.setTransform (AffineTransform::scale (scale));
    board.setBounds (0, 0, Ui::Board::W, Ui::Board::H);
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
