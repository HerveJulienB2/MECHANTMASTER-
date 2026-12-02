#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Palette reprise de Phosphor XY : gris clair mat, encre sombre, accent vert, phosphore.
// S'y ajoutent la carrosserie sombre de la baie de racks et une couleur repere par module.
namespace Theme
{
    inline const juce::Colour panelTop    { 0xffdadcd9 };
    inline const juce::Colour panelBottom { 0xffc8cbc7 };
    inline const juce::Colour ink         { 0xff25292b };
    inline const juce::Colour inkSoft     { 0xff6b7174 };
    inline const juce::Colour line        { 0xff9a9f9b };
    inline const juce::Colour recess      { 0xffe8eae7 };
    inline const juce::Colour accent      { 0xff1f9d57 };
    inline const juce::Colour accentLit   { 0xff3fe07d };
    inline const juce::Colour crtGreen    { 0xff7dffa0 };
    inline const juce::Colour cabinetTop  { 0xff2c2f31 };
    inline const juce::Colour cabinetBot  { 0xff17191a };
    inline const juce::Colour vuFace      { 0xfff1e6c8 };
    inline const juce::Colour warnRed     { 0xffd2402f };

    // repere de couleur de chaque rack (EQ, COMP, DUCK, DRIVE, GLITCH)
    inline juce::Colour rackColour (int r)
    {
        static const juce::uint32 c[] = { 0xff2f6db5, 0xffd9822b, 0xff1f9d57, 0xffc0392b, 0xff8b4fb0 };
        return juce::Colour (c[juce::jlimit (0, 4, r)]);
    }
}

inline juce::Font uiFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Font monoFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

// Texte grave dans la tole : un liseré clair decale sous l'encre.
inline void drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                          juce::Justification j, juce::Colour ink = Theme::ink)
{
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawText (text, r.translated (0.0f, 1.0f), j, false);
    g.setColour (ink);
    g.drawText (text, r, j, false);
}

// Esprit appareils de laboratoire des annees 60 (Braun / Dieter Rams) :
// surfaces mates, boutons sobres (aluminium brosse ou noirs), touches plates, un seul accent de couleur.
class LabLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LabLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, Theme::ink);
        setColour (juce::Slider::textBoxOutlineColourId, Theme::line.withAlpha (0.7f));
        setColour (juce::Slider::textBoxBackgroundColourId, Theme::recess);
        setColour (juce::Slider::textBoxHighlightColourId, Theme::accent.withAlpha (0.4f));
        setColour (juce::Label::textColourId, Theme::ink);
        setColour (juce::TextEditor::textColourId, Theme::ink);
        setColour (juce::TextEditor::backgroundColourId, Theme::recess);
        setColour (juce::TextEditor::highlightColourId, Theme::accent.withAlpha (0.35f));
        setColour (juce::CaretComponent::caretColourId, Theme::ink);
        setColour (juce::PopupMenu::backgroundColourId, Theme::recess);
        setColour (juce::PopupMenu::textColourId, Theme::ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::accent);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, Theme::ink);
        setColour (juce::TooltipWindow::textColourId, Theme::recess);
    }

    juce::Font getLabelFont (juce::Label&) override { return monoFont (10.0f); }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (monoFont (10.0f));
        return l;
    }

    void drawLabel (juce::Graphics& g, juce::Label& label) override
    {
        // fenetre de lecture en creux
        if (dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr && ! label.isBeingEdited())
        {
            auto r = label.getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (Theme::recess);
            g.fillRoundedRectangle (r, 2.5f);
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.drawLine (r.getX() + 2.0f, r.getY() + 0.8f, r.getRight() - 2.0f, r.getY() + 0.8f, 1.0f);
            g.setColour (Theme::line.withAlpha (0.7f));
            g.drawRoundedRectangle (r, 2.5f, 0.8f);
            g.setColour (Theme::ink);
            g.setFont (monoFont (9.5f));
            g.drawFittedText (label.getText(), label.getLocalBounds().reduced (2, 0), juce::Justification::centred, 1);
            return;
        }
        LookAndFeel_V4::drawLabel (g, label);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        using juce::Colour;
        const bool metal = (bool) slider.getProperties()["metal"];
        const int steps = (int) slider.getProperties().getWithDefault ("steps", 0);
        const auto swatch = slider.getProperties().contains ("cap")
                                ? Colour ((juce::uint32) (juce::int64) slider.getProperties()["cap"]) : Colour();

        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto c = bounds.getCentre();
        const float outerR = size * 0.5f;

        // graduations imprimees (une par position pour les commutateurs)
        const int ticks = steps > 1 ? steps - 1 : 10;
        for (int i = 0; i <= ticks; ++i)
        {
            const float a = startAngle + (float) i / (float) ticks * (endAngle - startAngle);
            const bool major = steps > 1 || (i % 5) == 0;
            g.setColour (Theme::inkSoft.withAlpha (major ? 1.0f : 0.65f));
            if (steps > 1)
            {
                const auto p = c.getPointOnCircumference (outerR * 0.90f, a);
                g.fillEllipse (p.x - 1.6f, p.y - 1.6f, 3.2f, 3.2f);
            }
            else
                g.drawLine (juce::Line<float> (c.getPointOnCircumference (outerR * (major ? 0.80f : 0.86f), a),
                                               c.getPointOnCircumference (outerR * 0.97f, a)),
                            major ? 1.3f : 0.9f);
        }

        const float R = outerR * 0.70f;
        const float a = startAngle + sliderPos * (endAngle - startAngle);

        // ombre douce
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillEllipse (c.x - R + 1.5f, c.y - R + 3.5f, R * 2.0f, R * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillEllipse (c.x - R + 0.5f, c.y - R + 1.5f, R * 2.0f, R * 2.0f);

        if (metal)
        {
            g.setGradientFill (juce::ColourGradient (Colour (0xff3b3e40), c.x - R * 0.6f, c.y - R * 0.8f,
                                                     Colour (0xff0c0d0e), c.x + R * 0.6f, c.y + R * 0.9f, false));
            g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);

            const float D = R * 0.84f;
            g.setGradientFill (juce::ColourGradient (Colour (0xfff3f4f2), c.x - D * 0.7f, c.y - D * 0.8f,
                                                     Colour (0xff9ca0a2), c.x + D * 0.8f, c.y + D * 0.9f, false));
            g.fillEllipse (c.x - D, c.y - D, D * 2.0f, D * 2.0f);

            for (int i = 1; i <= 14; ++i)
            {
                const float rr = D * (float) i / 15.0f;
                g.setColour ((i % 2 ? juce::Colours::white : juce::Colours::black).withAlpha (0.07f));
                g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 1.0f);
            }
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawEllipse (c.x - D, c.y - D, D * 2.0f, D * 2.0f, 1.0f);

            g.setColour (Colour (0xff2a2d2f));
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (D * 0.45f, a),
                                           c.getPointOnCircumference (D * 0.92f, a)), 2.4f);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (Colour (0xff4a4d50), c.x - R * 0.5f, c.y - R * 0.7f,
                                                     Colour (0xff0d0e0f), c.x + R * 0.7f, c.y + R * 0.9f, false));
            g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);

            const float D = R * 0.80f;
            g.setGradientFill (juce::ColourGradient (Colour (0xff2f3133), c.x - D * 0.6f, c.y - D * 0.8f,
                                                     Colour (0xff0a0b0b), c.x + D * 0.6f, c.y + D, false));
            g.fillEllipse (c.x - D, c.y - D, D * 2.0f, D * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawEllipse (c.x - D, c.y - D, D * 2.0f, D * 2.0f, 1.0f);

            // capuchon de couleur (facon boutons de console)
            if (! swatch.isTransparent())
            {
                const float C = D * 0.42f;
                g.setGradientFill (juce::ColourGradient (swatch.brighter (0.35f), c.x - C, c.y - C,
                                                         swatch.darker (0.4f), c.x + C, c.y + C, false));
                g.fillEllipse (c.x - C, c.y - C, C * 2.0f, C * 2.0f);
            }

            g.setColour (Colour (0xfff2f2f0));
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (D * (swatch.isTransparent() ? 0.30f : 0.50f), a),
                                           c.getPointOnCircumference (R * 0.95f, a)), 2.4f);
        }
    }

    // Touche plate avec temoin lumineux : le temoin indique l'etat actif.
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        using juce::Colour;
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        const auto lit = b.getProperties().contains ("led")
                             ? Colour ((juce::uint32) (juce::int64) b.getProperties()["led"]) : Theme::accentLit;

        g.setColour (juce::Colours::black.withAlpha (0.14f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.5f);

        g.setGradientFill (juce::ColourGradient (on ? Colour (0xffb9bdb8) : Colour (0xffe8eae6), r.getX(), r.getY(),
                                                 on ? Colour (0xffc7cac6) : Colour (0xffc6c9c5), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.5f);
        if (highlighted || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.0f : 0.25f));
            g.fillRoundedRectangle (r, 3.5f);
        }
        g.setColour (Theme::line);
        g.drawRoundedRectangle (r, 3.5f, 1.0f);

        if (on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.drawLine (r.getX() + 3.0f, r.getY() + 1.5f, r.getRight() - 3.0f, r.getY() + 1.5f, 2.0f);
        }

        const auto led = juce::Rectangle<float> (r.getX() + 7.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
        if (on)
        {
            g.setColour (lit.withAlpha (0.35f));
            g.fillEllipse (led.expanded (3.0f));
        }
        g.setColour (on ? lit : Colour (0xff8a8f8b));
        g.fillEllipse (led);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (led, 1.0f);

        g.setColour (Theme::ink);
        g.setFont (uiFont (10.0f, true));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (16.0f).toNearestInt(), juce::Justification::centred);
    }
};
