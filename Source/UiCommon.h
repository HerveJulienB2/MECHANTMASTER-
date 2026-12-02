#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "BinaryData.h"

// Elements communs de l'interface : palette, polices embarquees, matieres (textures),
// potards en filmstrip 3D, poussoirs lumineux, gravure et ruban Dymo.
namespace Ui
{
    using namespace juce;

    // --- palette --------------------------------------------------------------------------
    inline const Colour ink        { 0xff232729 };
    inline const Colour inkSoft    { 0xff565d61 };
    inline const Colour phosphor   { 0xff7dffa0 };
    inline const Colour phosphorHi { 0xffc2ffd3 };
    inline const Colour phosphorTx { 0xffb4ffc9 };
    inline const Colour amber      { 0xffe0a92e };
    inline const Colour rackColour[7] = { Colour (0xff2f6db5), Colour (0xffd9822b), Colour (0xff1f9d57), Colour (0xffc0392b),
                                          Colour (0xff8b4fb0), Colour (0xff2b9aa0), Colour (0xffc9a227) };

    // --- polices ---------------------------------------------------------------------------
    struct Fonts
    {
        Typeface::Ptr a600, a600i, a700, a800, a800x, narrow, mono500, mono600;

        static Fonts& get()
        {
            static Fonts f;
            return f;
        }

    private:
        Fonts()
        {
            auto tf = [] (const void* d, int n) { return Typeface::createSystemTypefaceFor (d, (size_t) n); };
            a600    = tf (BinaryData::Archivo600_ttf, BinaryData::Archivo600_ttfSize);
            a600i   = tf (BinaryData::Archivo600i_ttf, BinaryData::Archivo600i_ttfSize);
            a700    = tf (BinaryData::Archivo700_ttf, BinaryData::Archivo700_ttfSize);
            a800    = tf (BinaryData::Archivo800_ttf, BinaryData::Archivo800_ttfSize);
            a800x   = tf (BinaryData::Archivo800x_ttf, BinaryData::Archivo800x_ttfSize);
            narrow  = tf (BinaryData::ArchivoNarrow700_ttf, BinaryData::ArchivoNarrow700_ttfSize);
            mono500 = tf (BinaryData::IBMPlexMono500_ttf, BinaryData::IBMPlexMono500_ttfSize);
            mono600 = tf (BinaryData::IBMPlexMono600_ttf, BinaryData::IBMPlexMono600_ttfSize);
        }
    };

    // taille en px CSS (taille du cadratin) et espacement des lettres en em
    inline Font font (Typeface::Ptr t, float px, float tracking = 0.0f)
    {
        Font f (FontOptions (t).withPointHeight (px));
        f.setExtraKerningFactor (tracking);
        return f;
    }

    // --- images ----------------------------------------------------------------------------
    struct Images
    {
        Image panel, brushed, dark, knobCap, knobGrey, knobMetal;

        static Images& get()
        {
            static Images i;
            return i;
        }

    private:
        Images()
        {
            auto load = [] (const void* d, int n) { return ImageCache::getFromMemory (d, n); };
            panel     = load (BinaryData::tex_panel_png, BinaryData::tex_panel_pngSize);
            brushed   = load (BinaryData::tex_brushed_png, BinaryData::tex_brushed_pngSize);
            dark      = load (BinaryData::tex_dark_png, BinaryData::tex_dark_pngSize);
            knobCap   = load (BinaryData::knob_cap_png, BinaryData::knob_cap_pngSize);
            knobGrey  = load (BinaryData::knob_grey_png, BinaryData::knob_grey_pngSize);
            knobMetal = load (BinaryData::knob_metal_png, BinaryData::knob_metal_pngSize);
        }
    };

    // remplit une forme avec une matiere repetee ; la texture de 512 px est affichee a l'echelle scale
    inline void fillTexture (Graphics& g, const Path& p, const Image& tex, float scale, Colour base)
    {
        g.setColour (base);
        g.fillPath (p);
        g.setFillType (FillType (tex, AffineTransform::scale (scale)));
        g.fillPath (p);
    }

    inline void fillTexture (Graphics& g, Rectangle<float> r, float corner, const Image& tex, float scale, Colour base)
    {
        Path p;
        p.addRoundedRectangle (r, corner);
        fillTexture (g, p, tex, scale, base);
    }

    // biseau d'un panneau : lumiere en haut, ombre en bas
    inline void bevel (Graphics& g, Rectangle<float> r, float corner, float topAlpha = 0.9f, float bottomAlpha = 0.18f)
    {
        g.saveState();
        Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        g.setColour (Colours::white.withAlpha (topAlpha));
        g.fillRect (r.withHeight (1.0f));
        g.setColour (Colours::black.withAlpha (bottomAlpha));
        g.fillRect (r.withTop (r.getBottom() - 2.0f));
        g.restoreState();
    }

    // ombre portee douce (plusieurs couches)
    inline void dropShadow (Graphics& g, Rectangle<float> r, float corner, float strength = 1.0f)
    {
        for (int i = 6; i >= 1; --i)
        {
            const float e = (float) i * 1.6f;
            g.setColour (Colours::black.withAlpha (0.075f * strength));
            g.fillRoundedRectangle (r.expanded (e * 0.5f).translated (0.0f, e * 0.7f), corner + e);
        }
    }

    // --- gravure et Dymo ---------------------------------------------------------------------
    // texte grave dans le metal : creux sombre, liseré clair dessous, ombre fine dessus
    inline void engraved (Graphics& g, const String& text, Rectangle<float> r, const Font& f,
                          Justification j = Justification::centred, float alpha = 0.82f)
    {
        g.setFont (f);
        g.setColour (Colours::white.withAlpha (0.78f));
        g.drawText (text, r.translated (0.0f, 1.0f), j, false);
        g.setColour (Colours::black.withAlpha (0.25f));
        g.drawText (text, r.translated (0.0f, -0.5f), j, false);
        g.setColour (Colour (0xff262a2c).withAlpha (alpha));
        g.drawText (text, r, j, false);
    }

    // ruban Dymo : bande noire brillante, lettres en relief blanc casse, legerement de travers
    inline Rectangle<float> dymoBounds (const String& text, Point<float> centre, float px = 8.5f)
    {
        const auto f = font (Fonts::get().narrow, px, 0.09f);
        const float w = GlyphArrangement::getStringWidth (f, text) + 8.0f;
        return Rectangle<float> (w, 12.0f).withCentre (centre);
    }

    inline void dymo (Graphics& g, const String& text, Point<float> centre, float tiltDeg = 0.0f, float px = 8.5f)
    {
        const auto f = font (Fonts::get().narrow, px, 0.09f);
        const auto r = dymoBounds (text, centre, px);
        Graphics::ScopedSaveState s (g);
        g.addTransform (AffineTransform::rotation (degreesToRadians (tiltDeg), centre.x, centre.y));

        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f).expanded (0.3f), 1.8f);
        ColourGradient tape = ColourGradient::vertical (Colour (0xff3c3d3e), r.getY(), Colour (0xff0b0b0c), r.getBottom());
        tape.addColour (0.38, Colour (0xff1b1b1c));
        g.setGradientFill (tape);
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (Colours::white.withAlpha (0.14f));
        g.fillRect (r.reduced (1.0f, 0.0f).withHeight (1.0f));

        g.setFont (f);
        g.setColour (Colours::black.withAlpha (0.9f));
        g.drawText (text, r.translated (0.0f, -0.6f), Justification::centred, false);
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawText (text, r.translated (0.0f, 0.6f), Justification::centred, false);
        g.setColour (Colour (0xfff3f3ee));
        g.drawText (text, r, Justification::centred, false);
    }

    // --- vis -----------------------------------------------------------------------------------
    inline void screw (Graphics& g, Point<float> c, float r, float slotAngle)
    {
        g.setColour (Colours::black.withAlpha (0.42f));
        g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (c.translated (0.0f, 1.0f)));
        ColourGradient grad (Colour (0xfff4f6f7), c.x - r * 0.4f, c.y - r * 0.5f, Colour (0xff6b7073), c.x + r * 0.6f, c.y + r * 0.8f, true);
        grad.addColour (0.5, Colour (0xffb7bcbf));
        g.setGradientFill (grad);
        g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (c));
        const float dx = std::cos (slotAngle) * r * 0.66f, dy = std::sin (slotAngle) * r * 0.66f;
        g.setColour (Colour (0xff3e4244));
        g.drawLine (c.x - dx, c.y - dy, c.x + dx, c.y + dy, r * 0.25f);
    }

    //==========================================================================================
    // Potard : image 3D pre-rendue vue de dessus, 64 positions de -135 a +135 degres.
    class FilmKnob : public Slider
    {
    public:
        enum Kind { grey, cap, metal };

        FilmKnob (Kind k, int imageSize) : kind (k), size (imageSize)
        {
            setSliderStyle (RotaryHorizontalVerticalDrag);
            setTextBoxStyle (NoTextBox, false, 0, 0);
            setRotaryParameters (degreesToRadians (225.0f), degreesToRadians (495.0f), true);
            setMouseDragSensitivity (240);
            setScrollWheelEnabled (true);
            setVelocityBasedMode (false);
            setPaintingIsUnclipped (true);
        }

        void paint (Graphics& g) override
        {
            const auto& im = Images::get();
            const Image& strip = kind == cap ? im.knobCap : (kind == metal ? im.knobMetal : im.knobGrey);
            const int fw = strip.getWidth();
            const int frames = strip.getHeight() / fw;
            const double prop = valueToProportionOfLength (getValue());
            const int frame = jlimit (0, frames - 1, roundToInt (prop * (frames - 1)));
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            const auto r = getLocalBounds().toFloat();
            g.drawImage (strip, r.getX(), r.getY(), r.getWidth(), r.getHeight(), 0, frame * fw, fw, fw);
        }

        // seule la partie visible du potard reagit (l'image contient aussi son ombre)
        bool hitTest (int x, int y) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            return c.getDistanceFrom ({ (float) x, (float) y }) < (float) size * 0.36f;
        }

        Kind kind;
        int size;
    };

    //==========================================================================================
    // Poussoir lumineux : lentille verte sertie dans un cadre anodise noir, legende gravee a cote.
    class PushKey : public Button
    {
    public:
        explicit PushKey (const String& label) : Button (label)
        {
            setClickingTogglesState (true);
            setMouseCursor (MouseCursor::PointingHandCursor);
        }

        float labelPx = 8.5f;

        int idealWidth() const
        {
            return 24 + 7 + roundToInt (GlyphArrangement::getStringWidth (font (Fonts::get().a700, labelPx, 0.11f), getButtonText())) + 4;
        }

        void paintButton (Graphics& g, bool over, bool down) override
        {
            const auto b = getLocalBounds().toFloat();
            const auto bezel = Rectangle<float> (b.getX(), b.getCentreY() - 9.0f, 24.0f, 18.0f);
            drawLens (g, bezel, getToggleState(), over, down);
            engraved (g, getButtonText(), b.withLeft (bezel.getRight() + 7.0f), font (Fonts::get().a700, labelPx, 0.11f),
                      Justification::centredLeft);
        }

        static void drawLens (Graphics& g, Rectangle<float> bezel, bool on, bool over = false, bool down = false)
        {
            // cadre anodise
            g.setColour (Colours::white.withAlpha (0.75f));
            g.fillRoundedRectangle (bezel.translated (0.0f, 1.0f), 3.0f);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (bezel.translated (0.0f, 2.0f).expanded (0.5f), 3.5f);
            g.setGradientFill (ColourGradient::vertical (Colour (0xff43474a), bezel.getY(), Colour (0xff0d0e10), bezel.getBottom()));
            g.fillRoundedRectangle (bezel, 3.0f);
            g.setColour (Colours::white.withAlpha (0.2f));
            g.fillRect (bezel.reduced (2.0f, 0.0f).withHeight (1.0f));

            auto lens = bezel.reduced (3.0f);
            if (down) lens = lens.translated (0.0f, 0.5f);

            if (on)
            {
                // halo
                for (int i = 3; i >= 1; --i)
                {
                    g.setColour (Colour (0xff3fe07d).withAlpha (0.12f));
                    g.fillRoundedRectangle (lens.expanded ((float) i * 1.6f), 2.0f + (float) i);
                }
                ColourGradient lg (Colour (0xfff0fff4), lens.getCentreX(), lens.getY() + lens.getHeight() * 0.4f,
                                   Colour (0xff127a3c), lens.getRight(), lens.getBottom(), true);
                lg.addColour (0.22, Colour (0xff9dfcbc));
                lg.addColour (0.58, Colour (0xff33cf72));
                g.setGradientFill (lg);
            }
            else
            {
                ColourGradient lg (Colour (over ? 0xff6a796f : 0xff5d6b62), lens.getCentreX(), lens.getY() + lens.getHeight() * 0.4f,
                                   Colour (0xff141a16), lens.getRight(), lens.getBottom(), true);
                lg.addColour (0.55, Colour (0xff2c3830));
                g.setGradientFill (lg);
            }
            g.fillRoundedRectangle (lens, 1.5f);

            // reflet de la lentille
            ColourGradient spec (Colours::white.withAlpha (0.55f), lens.getX(), lens.getY(),
                                 Colours::transparentWhite, lens.getX() + lens.getWidth() * 0.45f, lens.getY() + lens.getHeight() * 0.55f, false);
            g.setGradientFill (spec);
            g.fillRoundedRectangle (lens, 1.5f);
            g.setColour (Colours::black.withAlpha (on ? 0.12f : 0.4f));
            g.drawRoundedRectangle (lens, 1.5f, 0.6f);
        }
    };

    //==========================================================================================
    // Ecran cathodique : fond phosphore, vignette, lignes de balayage, reflet de la vitre.
    inline void crtBackground (Graphics& g, Rectangle<float> r, float corner)
    {
        ColourGradient bg (Colour (0xff12251c), r.getCentreX(), r.getY() + r.getHeight() * 0.45f,
                           Colour (0xff040806), r.getRight() + r.getWidth() * 0.1f, r.getBottom(), true);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, corner);
    }

    inline void crtGrid (Graphics& g, Rectangle<float> r, int nx, int ny)
    {
        g.setColour (phosphor.withAlpha (0.13f));
        for (int i = 1; i < nx; ++i) g.drawVerticalLine (roundToInt (r.getX() + r.getWidth() * i / nx), r.getY(), r.getBottom());
        for (int j = 1; j < ny; ++j) g.drawHorizontalLine (roundToInt (r.getY() + r.getHeight() * j / ny), r.getX(), r.getRight());
    }

    inline void crtGlass (Graphics& g, Rectangle<float> r, float corner)
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        g.setColour (Colours::black.withAlpha (0.22f));
        for (float y = r.getY(); y < r.getBottom(); y += 3.0f)
            g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
        // vignette interne
        ColourGradient v (Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                          Colours::black.withAlpha (0.75f), r.getX() - 4.0f, r.getY() - 4.0f, true);
        v.addColour (0.7, Colours::transparentBlack);
        g.setGradientFill (v);
        g.fillRect (r);
        // reflet oblique de la vitre
        Path glare;
        glare.startNewSubPath (r.getX(), r.getY());
        glare.lineTo (r.getX() + r.getWidth() * 0.42f, r.getY());
        glare.lineTo (r.getX(), r.getY() + r.getHeight() * 0.62f);
        glare.closeSubPath();
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.11f), r.getX(), r.getY(),
                                           Colours::white.withAlpha (0.02f), r.getX() + r.getWidth() * 0.25f, r.getY() + r.getHeight() * 0.3f, false));
        g.fillPath (glare);
    }

    // trace lumineux : halo large et doux, puis trait fin
    inline void glowStroke (Graphics& g, const Path& p, float width = 1.4f, float glowWidth = 5.0f, Colour c = phosphor)
    {
        g.setColour (c.withAlpha (0.10f));
        g.strokePath (p, PathStrokeType (glowWidth * 1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c.withAlpha (0.20f));
        g.strokePath (p, PathStrokeType (glowWidth, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (phosphorHi);
        g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
    }

    inline void glowText (Graphics& g, const String& t, Rectangle<float> r, const Font& f, Justification j, Colour c = phosphorHi)
    {
        g.setFont (f);
        g.setColour (phosphor.withAlpha (0.25f));
        for (auto d : { Point<float> (-1, 0), Point<float> (1, 0), Point<float> (0, -1), Point<float> (0, 1) })
            g.drawText (t, r.translated (d.x, d.y), j, false);
        g.setColour (c);
        g.drawText (t, r, j, false);
    }
}
