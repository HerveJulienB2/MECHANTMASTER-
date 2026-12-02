// Rend l'interface dans un PNG (x2), apres avoir fait tourner un peu d'audio pour animer les ecrans.
#include "../Source/PluginEditor.h"

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const String out = argc > 1 ? argv[1] : "snapshot.png";
    MechantProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    for (auto id : { "duck_on", "glitch_on", "glue_on" }) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (1.0f); }
    p.apvts.getParameter ("eq_low_g")->setValueNotifyingHost (p.apvts.getParameter ("eq_low_g")->convertTo0to1 (2.5f));
    p.apvts.getParameter ("eq_air_g")->setValueNotifyingHost (p.apvts.getParameter ("eq_air_g")->convertTo0to1 (3.0f));
    p.apvts.getParameter ("comp_thresh")->setValueNotifyingHost (p.apvts.getParameter ("comp_thresh")->convertTo0to1 (-20.0f));
    Random rnd (3);
    for (int b = 0; b < 48000 * 12 / 512; ++b)
    {
        AudioBuffer<float> buf (2, 512); MidiBuffer midi;
        for (int i = 0; i < 512; ++i)
        {
            const long n = (long) b * 512 + i;
            const float t = (float) (n % 24000) / 48000.0f;
            const float kick = std::sin (2.0f * 3.14159f * (50.0f + 120.0f * std::exp (-t * 30.0f)) * t) * std::exp (-t * 8.0f);
            const float noise = (rnd.nextFloat() * 2.0f - 1.0f) * 0.12f;
            buf.setSample (0, i, 0.5f * kick + noise);
            buf.setSample (1, i, 0.5f * kick + 0.6f * noise + 0.4f * (rnd.nextFloat() * 2.0f - 1.0f) * 0.12f);
        }
        p.processBlock (buf, midi);
    }
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1100, 980);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    File f (File::getCurrentWorkingDirectory().getChildFile (out));
    f.deleteFile();
    FileOutputStream os (f);
    PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
