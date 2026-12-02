#pragma once

#include "Panels.h"

namespace Ui
{
    //==========================================================================================
    // Patch : tirer un cable d'une sortie vers l'entree d'un module pour qu'il suive celui-ci
    class PatchBay : public Component
    {
    public:
        explicit PatchBay (MechantProcessor& p) : proc (p) { setRepaintsOnMouseActivity (false); }

        std::function<void()> onOrderChanged;

        void paint (Graphics& g) override;
        void mouseDown (const MouseEvent& e) override;
        void mouseDrag (const MouseEvent& e) override;
        void mouseUp (const MouseEvent& e) override;

    private:
        // noeud 0 : INPUT, 1..7 : racks (Params::Rack + 1), 8 : OUTPUT
        static float nodeX (int node) { return 26.0f + (float) node * 36.0f; }
        static constexpr float yIn = 52.0f, yOut = 94.0f;
        int jackAt (Point<float> p, bool& isOut) const;
        void drawCable (Graphics& g, Point<float> a, Point<float> b, Colour c) const;

        MechantProcessor& proc;
        int dragFrom = -1;
        bool dragFromOut = true;
        Point<float> dragPos;
    };

    //==========================================================================================
    class LufsPanel : public Component
    {
    public:
        explicit LufsPanel (MechantProcessor& p) : proc (p) {}
        void paint (Graphics& g) override;
        void mouseUp (const MouseEvent& e) override;

    private:
        Rectangle<float> screenArea() const { return getLocalBounds().toFloat().reduced (6.0f); }
        MechantProcessor& proc;
        Rectangle<float> numberArea, targetArea;
    };

    //==========================================================================================
    // Section de sortie : entree, etage analogique, auto-gain, plafond, sortie, ecreteur, true peak
    class OutputPanel : public Component
    {
    public:
        explicit OutputPanel (MechantProcessor& p);
        void paint (Graphics& g) override;
        void resized() override;
        void tick();

    private:
        struct Item
        {
            const char* label;
            const char* param;
            FilmKnob::Kind kind;
            std::function<String (RangedAudioParameter&)> fmt;
            std::unique_ptr<FilmKnob> knob;
            std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
            RangedAudioParameter* prm = nullptr;
            Rectangle<float> textArea;
            float tilt = 0.0f;
        };

        MechantProcessor& proc;
        std::vector<std::unique_ptr<Item>> items;
        PushKey analogKey { "ANALOG" }, clipKey { "CLIP" };
        std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> analogAtt, clipAtt;
        Rectangle<float> tpArea;
        float tpHold = -100.0f;
    };

    //==========================================================================================
    // Le chassis : rails, en-tete, racks, sortie, lumiere de studio
    class Board : public Component, private Timer
    {
    public:
        static constexpr int W = 1100, H = 980;
        explicit Board (MechantProcessor& p);
        ~Board() override { stopTimer(); }

        void paint (Graphics& g) override;
        void paintOverChildren (Graphics& g) override;
        void resized() override;

    private:
        void timerCallback() override;
        void placeRacks (bool animate);
        Rectangle<int> slotBounds (int slot) const { return { 34, 162 + slot * 106, RackPanel::W, RackPanel::H }; }

        MechantProcessor& proc;
        PatchBay patch;
        LufsPanel lufs;
        OutputPanel output;
        std::unique_ptr<RackPanel> racks[Params::numRacks];
        std::array<int, Params::numRacks> shownOrder {};
        RackPanel* dragging = nullptr;
        int dragStartY = 0;
        TooltipWindow tooltips { this, 600 };
    };
}

class MechantEditor : public juce::AudioProcessorEditor
{
public:
    explicit MechantEditor (MechantProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0e0f10)); }

private:
    MechantProcessor& proc;
    Ui::Board board;
    juce::ComponentBoundsConstrainer constrainer;
};
