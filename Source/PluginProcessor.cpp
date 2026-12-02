#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

MechantProcessor::MechantProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "MECHANT", Params::createLayout()),
      eqRack (apvts), compRack (apvts), duckRack (apvts), driveRack (apvts), glitchRack (apvts),
      glueRack (apvts), spaceRack (apvts),
      order (pack ({ Params::eq, Params::comp, Params::duck, Params::drive, Params::glitch, Params::glue, Params::space }))
{
    for (int r = 0; r < Params::numRacks; ++r)
        rackOnParam[r].bind (apvts, Params::onId (r));

    inGain.bind (apvts, "in_gain");
    outGain.bind (apvts, "out_gain");
    clipOn.bind (apvts, "clip_on");
    ceiling.bind (apvts, "ceiling");
    analogOn.bind (apvts, "analog_on");
    analogModel.bind (apvts, "analog_model");
    analogDrive.bind (apvts, "analog_drive");
    autoGainAmt.bind (apvts, "autogain");
    // latence connue des la creation (elle ne depend pas de la frequence d'echantillonnage) :
    // l'hote peut la compenser avant meme le premier prepareToPlay
    setLatencySamples (roundToInt (driveRack.latency() + outStage.latency()));
    for (int r = 0; r < Params::numRacks; ++r)
        if (Params::hasAutoGain (r))
            rackAuto[r].bind (apvts, Params::autoId (r));
}

bool MechantProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != layouts.getMainOutputChannelSet())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != AudioChannelSet::stereo() && sc != AudioChannelSet::mono())
            return false;
    }
    return true;
}

void MechantProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRateForUi = sampleRate;
    dryScratch.setSize (2, samplesPerBlock, false, true, true);

    eqRack.prepare (sampleRate);
    compRack.prepare (sampleRate);
    duckRack.prepare (sampleRate);
    driveRack.prepare (sampleRate, samplesPerBlock);
    glitchRack.prepare (sampleRate, samplesPerBlock);
    glueRack.prepare (sampleRate);
    spaceRack.prepare (sampleRate);
    loudness.prepare (sampleRate);
    for (auto& a : rackAg) a.prepare (sampleRate);
    globalAg.prepare (sampleRate);
    outStage.prepare (sampleRate, samplesPerBlock);
    outStage.setTargets (analogOn.on(), analogModel.choice(), analogDrive.get(), outGain.get(), clipOn.on(), ceiling.get(), true);

    for (int r = 0; r < Params::numRacks; ++r)
    {
        rackOn[r].reset (sampleRate, 0.03);
        rackOn[r].setCurrentAndTargetValue (rackOnParam[r].on() ? 1.0f : 0.0f);
    }

    inSm.reset (sampleRate, 0.05);     inSm.setCurrentAndTargetValue (dbToGain (inGain.get()));

    // latence constante : saturation x4 et section de sortie x4, toujours dans le chemin
    const float lat = driveRack.latency() + outStage.latency();
    jassert (std::abs (lat - std::round (lat)) < 1.0e-3f);
    setLatencySamples (roundToInt (lat));
}

std::uint32_t MechantProcessor::pack (const std::array<int, Params::numRacks>& o) noexcept
{
    std::uint32_t v = 0;
    for (int i = 0; i < Params::numRacks; ++i)
        v |= (std::uint32_t) (o[(size_t) i] & 7) << (3 * i);
    return v;
}

std::array<int, Params::numRacks> MechantProcessor::unpack (std::uint32_t v) noexcept
{
    std::array<int, Params::numRacks> o {};
    for (int i = 0; i < Params::numRacks; ++i)
        o[(size_t) i] = (int) ((v >> (3 * i)) & 7);
    return o;
}

std::array<int, Params::numRacks> MechantProcessor::getOrder() const noexcept
{
    return unpack (order.load (std::memory_order_acquire));
}

void MechantProcessor::setOrder (const std::array<int, Params::numRacks>& o) noexcept
{
    // on n'accepte qu'une permutation valide
    bool seen[Params::numRacks] {};
    for (auto r : o)
    {
        if (r < 0 || r >= Params::numRacks || seen[r]) return;
        seen[r] = true;
    }
    order.store (pack (o), std::memory_order_release);
}

void MechantProcessor::measure (const AudioBuffer<float>& b, int n, std::atomic<float>* rms, std::atomic<float>* peak)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        rms[ch].store (b.getRMSLevel (ch, 0, n), std::memory_order_relaxed);
        const float pk = b.getMagnitude (ch, 0, n);
        peak[ch].store (std::max (pk, peak[ch].load (std::memory_order_relaxed)), std::memory_order_relaxed);
    }
}

void MechantProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    auto main = getBusBuffer (buffer, true, 0);
    if (main.getNumChannels() < 2) return;

    // sidechain externe (bus 1), s'il est connecte
    AudioBuffer<float> scBuf;
    const AudioBuffer<float>* sc = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        scBuf = getBusBuffer (buffer, true, 1);
        if (scBuf.getNumChannels() > 0) sc = &scBuf;
    }
    sidechainConnected.store (sc != nullptr, std::memory_order_relaxed);

    // tempo et position de l'hote ; horloge interne si le transport est arrete
    TransportInfo t;
    const double fs = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            playing = pos->getIsPlaying();
            if (playing)
                if (auto ppq = pos->getPpqPosition()) internalPpq = *ppq;
        }
    t.bpm = jlimit (20.0, 400.0, t.bpm);
    t.samplesPerBeat = fs * 60.0 / t.bpm;
    t.ppqAtBlockStart = internalPpq;
    internalPpq += n / t.samplesPerBeat;
    ppqForUi.store (t.ppqAtBlockStart, std::memory_order_relaxed);
    bpmForUi.store (t.bpm, std::memory_order_relaxed);

    // gain d'entree
    inSm.setTargetValue (dbToGain (inGain.get()));
    for (int i = 0; i < n; ++i)
    {
        const float g = inSm.getNextValue();
        main.getWritePointer (0)[i] *= g;
        main.getWritePointer (1)[i] *= g;
    }
    measure (main, n, inRms, inPeak);
    globalAg.measureIn (main, n);

    // les racks, dans l'ordre choisi
    const auto o = getOrder();
    for (int slot = 0; slot < Params::numRacks; ++slot)
    {
        const int r = o[(size_t) slot];

        if (r == Params::drive)          // la saturation gere elle-meme son bypass (latence constante)
        {
            const bool active = driveRack.isActive();
            if (active) rackAg[r].measureIn (main, n);
            driveRack.process (main, n);
            if (active) rackAg[r].apply (main, n, rackAuto[r].on() ? 1.0f : 0.0f);
            continue;
        }

        auto& on = rackOn[r];
        on.setTargetValue (rackOnParam[r].on() ? 1.0f : 0.0f);
        if (! on.isSmoothing() && on.getTargetValue() < 0.5f)
        {
            if (r == Params::comp) compRack.gainReduction.store (0.0f);
            if (r == Params::duck) duckRack.currentGain.store (1.0f);
            if (r == Params::glitch) glitchRack.activity.store (0.0f);
            if (r == Params::glue) glueRack.activeGrains.store (0.0f);
            continue;
        }

        const bool fading = on.isSmoothing();
        if (fading)
            for (int ch = 0; ch < 2; ++ch)
                dryScratch.copyFrom (ch, 0, main, ch, 0, n);

        const bool ag = Params::hasAutoGain (r);
        if (ag) rackAg[r].measureIn (main, n);

        switch (r)
        {
            case Params::eq:     eqRack.process (main, n); break;
            case Params::comp:   compRack.process (main, n); break;
            case Params::duck:   duckRack.process (main, n, t, sc); break;
            case Params::glitch: glitchRack.process (main, n, t); break;
            case Params::glue:   glueRack.process (main, n); break;
            case Params::space:  spaceRack.process (main, n); break;
            default: break;
        }

        // auto-gain du module : compare avant/apres et compense (le volume ne trompe plus l'oreille)
        if (ag) rackAg[r].apply (main, n, rackAuto[r].on() ? 1.0f : 0.0f);

        if (fading)
            for (int i = 0; i < n; ++i)
            {
                const float w = on.getNextValue();
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* d = main.getWritePointer (ch);
                    d[i] = dryScratch.getSample (ch, i) * (1.0f - w) + d[i] * w;
                }
            }
    }

    // auto-gain global : la sortie des racks est ramenee a la sonie de l'entree
    globalAg.apply (main, n, autoGainAmt.get());

    // section de sortie sur-echantillonnee : etage analogique, gain, ecreteur doux
    outStage.setTargets (analogOn.on(), analogModel.choice(), analogDrive.get(), outGain.get(), clipOn.on(), ceiling.get());
    outStage.process (main, n);

    {
        const auto* L = main.getReadPointer (0);
        const auto* R = main.getReadPointer (1);
        for (int i = 0; i < n; i += 2)
        {
            scope.push (0.5f * (L[i] + R[i]));
            scopeL.push (L[i]);
            scopeR.push (R[i]);
        }
    }

    measure (main, n, outRms, outPeak);
    loudness.process (main.getReadPointer (0), main.getReadPointer (1), n);
}

void MechantProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    const auto o = getOrder();
    String s;
    for (auto r : o) s << r;
    state.setProperty ("rackOrder", s, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MechantProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            const String s = tree.getProperty ("rackOrder").toString();
            if (s.length() == Params::numRacks)
            {
                std::array<int, Params::numRacks> o {};
                for (int i = 0; i < Params::numRacks; ++i)
                    o[(size_t) i] = s[i] - '0';
                setOrder (o);
            }
            apvts.replaceState (tree);
        }
}

AudioProcessorEditor* MechantProcessor::createEditor()
{
    return new MechantEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MechantProcessor();
}
