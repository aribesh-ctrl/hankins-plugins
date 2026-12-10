#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "PulsoMode.h"
#include "LancasterMode.h"

using namespace heq;

TheEQAudioProcessor::TheEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TheEQ", createParameterLayout())
{
    for (int b = 0; b < kNumBands; ++b)
    {
        bandParams[(size_t) b].attach (apvts, b);
        dynGainDb[(size_t) b].store (0.0f);
    }

    phaseModeParam  = apvts.getRawParameterValue (ids::phaseMode);
    resolutionParam = apvts.getRawParameterValue (ids::resolution);
    crossoverParam  = apvts.getRawParameterValue (ids::crossover);
    characterParam  = apvts.getRawParameterValue (ids::character);
    analogQParam    = apvts.getRawParameterValue (ids::analogQ);
    outputGainParam = apvts.getRawParameterValue (ids::outputGain);
    bypassParam     = apvts.getRawParameterValue (hs::cid::bypass);
    autoGainParam   = apvts.getRawParameterValue (hs::cid::autoGain);
    deltaParam      = apvts.getRawParameterValue (hs::cid::delta);
    eqModeParam     = apvts.getRawParameterValue (ids::eqMode);

    // Presets de los tres modos en un solo menu (cada preset elige su modo)
    auto all = heq::presets::factory();
    for (auto& pr : all) pr.section = "Vuelo";
    for (auto& pr : vintage::pulso::presets (ids::eqMode, 1.0f)) all.push_back (pr);
    for (auto& pr : vintage::lancaster::presets (ids::eqMode, 2.0f)) all.push_back (pr);
    presets = std::make_unique<hs::PresetManager> (*this, all, "Vuelo EQ");

    startTimerHz (30);
}

TheEQAudioProcessor::~TheEQAudioProcessor()
{
    stopTimer();
    cancelPendingUpdate();
}

bool TheEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void TheEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);
    maxBlock = juce::jmax (samplesPerBlock, 32);

    for (auto& st : bands)
    {
        st = BandState {};
    }

    const int nCh = juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels()));
    linearEngine.prepare (sampleRate, maxBlock, nCh);
    linearEngine.reset();

    oversampling.reset();
    oversampling.initProcessing ((size_t) maxBlock);
    oversampling4.reset();
    oversampling4.initProcessing ((size_t) maxBlock);
    saturator.prepare (sampleRate * 2.0);
    saturator4.prepare (sampleRate * 4.0);

    monoScratch.assign ((size_t) maxBlock, 0.0f);
    auditionDry.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
    auditionMix = 0.0f; auditionLast = -1;
    output.prepare (sampleRate, maxBlock, nCh);
    outGainSmoothed = juce::Decibels::decibelsToGain (outputGainParam->load());
    lastPhaseMode = -1;
    vSat.prepare (sampleRate, maxBlock, nCh);
    lastEqMode = -1;

    rebuildLinearPhase (true);

    const int lat = computeLatency();
    wantedLatency.store (lat);
    reportedLatency.store (lat);
    setLatencySamples (lat);
}

// ----------------------------------------------------------------------------
BandSettings TheEQAudioProcessor::readBandSettings (int b) const
{
    const auto& p = bandParams[(size_t) b];
    BandSettings s;
    s.type       = (BandType) (int) p.type->load();
    s.freqHz     = p.freq->load();
    s.gainDb     = p.gain->load();
    s.q          = p.q->load();
    s.slopeIndex = (int) p.slope->load();
    s.analogQ    = analogQParam->load() > 0.5f;
    return s;
}

bool TheEQAudioProcessor::isBandOn (int b) const { return bandParams[(size_t) b].on->load() > 0.5f; }

int TheEQAudioProcessor::computeLatency() const
{
    // segun los modos EN USO (cambian con fundido, ver OutputStage)
    if (output.structure (0) != 0)
        return 0;   // Pulso y Lancaster: sin latencia
    int lat = 0;
    if (output.structure (1) != (int) PhaseMode::ZeroLatency)
        lat += linearEngine.getLatencySamples();
    if (output.structure (2) != (int) Character::Clean)
        lat += juce::roundToInt ((output.structure (3) == 1 ? oversampling4 : oversampling).getLatencyInSamples());
    return lat;
}

void TheEQAudioProcessor::handleAsyncUpdate()
{
    const int lat = wantedLatency.load();
    reportedLatency.store (lat);
    setLatencySamples (lat);
}

// ----------------------------------------------------------------------------
//  Fase lineal: se reconstruyen los kernels cuando cambia algo (30 veces/s)
// ----------------------------------------------------------------------------
void TheEQAudioProcessor::timerCallback()
{
    linearEngine.freeRetired();   // los filtros que el audio ya no usa se borran aqui, nunca en el hilo de audio
    if ((int) phaseModeParam->load() != (int) PhaseMode::ZeroLatency)
        rebuildLinearPhase (false);
}

void TheEQAudioProcessor::rebuildLinearPhase (bool force)
{
    const auto mode = (PhaseMode) (int) phaseModeParam->load();
    const double xover = crossoverParam->load();
    const int res = (int) resolutionParam->load();

    std::array<LinearPhaseEngine::BandSnapshot, kNumBands> snaps;
    std::vector<float> key;
    key.reserve (kNumBands * 8 + 2);

    for (int b = 0; b < kNumBands; ++b)
    {
        auto& s = snaps[(size_t) b];
        const auto& p = bandParams[(size_t) b];
        s.settings = readBandSettings (b);
        s.placement = (Placement) (int) p.placement->load();

        const bool inFir = (mode == PhaseMode::Linear) || (mode == PhaseMode::Mixed && s.settings.freqHz >= xover);
        s.active = isBandOn (b) && inFir;

        if (s.active && p.dynOn->load() > 0.5f && typeSupportsDynamics (s.settings.type))
            s.settings.gainDb += dynGainDb[(size_t) b].load();

        if (! s.active)
        {
            key.insert (key.end(), { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f });
            continue;
        }

        key.insert (key.end(), { 1.0f, (float) s.settings.type, (float) std::log (s.settings.freqHz) * 100.0f,
                                 (float) s.settings.gainDb, (float) std::log (s.settings.q) * 100.0f,
                                 (float) s.settings.slopeIndex, (float) s.placement, s.settings.analogQ ? 1.0f : 0.0f });
    }
    key.push_back ((float) res);
    key.push_back ((float) mode);

    bool changed = force || key.size() != lastLinearSnapshot.size();
    if (! changed)
        for (size_t i = 0; i < key.size(); ++i)
            if (std::abs (key[i] - lastLinearSnapshot[i]) > 0.02f) { changed = true; break; }

    if (! changed)
        return;

    lastLinearSnapshot = key;
    linearEngine.rebuild (snaps, res);
}

// ----------------------------------------------------------------------------
//  Una banda en un sub-bloque de 32 muestras
// ----------------------------------------------------------------------------
void TheEQAudioProcessor::processBand (int b, BandState& st, float* const* ch, int numCh,
                                       int start, int n, bool inIIR, bool analogQ, double fs)
{
    const auto& p = bandParams[(size_t) b];
    const bool on        = p.on->load() > 0.5f;
    const auto type      = (BandType) (int) p.type->load();
    const bool hasGain   = typeHasGain (type);
    const bool dynOn     = on && p.dynOn->load() > 0.5f && typeSupportsDynamics (type);
    const auto place     = numCh > 1 ? (Placement) (int) p.placement->load() : Placement::Stereo;
    const int slope      = (int) p.slope->load();

    // --- Suavizado de parametros (~15 ms) -----------------------------------
    const double tFreq = juce::jlimit (5.0, 0.485 * fs, (double) p.freq->load());
    const double tQ    = p.q->load();
    const double tGain = on ? (double) p.gain->load() : 0.0;

    if (! st.initialised)
    {
        st.freq = tFreq; st.q = tQ; st.gain = tGain;
        st.initialised = true;
    }
    else
    {
        const double a = 1.0 - std::exp (-(double) n / (0.015 * fs));
        st.freq = std::exp (std::log (st.freq) + (std::log (tFreq) - std::log (st.freq)) * a);
        st.q    = std::exp (std::log (st.q) + (std::log (tQ) - std::log (st.q)) * a);
        st.gain += (tGain - st.gain) * a;
        if (std::abs (st.gain - tGain) < 1.0e-3) st.gain = tGain;
    }

    // --- Detector de la EQ dinamica -----------------------------------------
    if (dynOn)
    {
        const double detQ = (type == BandType::Bell) ? st.q : 0.7071;
        if (st.detType != (int) type || std::abs (st.detFreq - st.freq) > 0.01 || std::abs (st.detQ - detQ) > 1.0e-4)
        {
            const double w0 = 2.0 * kPi * st.freq / fs;
            BiquadCoeffs c = (type == BandType::LowShelf)  ? designLowPass (w0, 0.7071)
                           : (type == BandType::HighShelf) ? designHighPass (w0, 0.7071)
                                                           : designBandPass (w0, detQ);
            for (auto& d : st.detector) d.c = c;
            st.detType = (int) type; st.detFreq = st.freq; st.detQ = detQ;
        }

        const double att = std::exp (-1.0 / (0.001 * (double) p.attack->load() * fs));
        const double rel = std::exp (-1.0 / (0.001 * (double) p.release->load() * fs));
        double env = st.env;

        for (int i = start; i < start + n; ++i)
        {
            double x;
            const double l = ch[0][i];
            const double r = numCh > 1 ? (double) ch[1][i] : l;

            switch (place)
            {
                case Placement::Mid:   x = std::abs (st.detector[0].process (0.5 * (l + r))); break;
                case Placement::Side:  x = std::abs (st.detector[0].process (0.5 * (l - r))); break;
                case Placement::Left:  x = std::abs (st.detector[0].process (l)); break;
                case Placement::Right: x = std::abs (st.detector[0].process (r)); break;
                case Placement::Stereo:
                default:
                    x = std::abs (st.detector[0].process (l));
                    if (numCh > 1) x = std::max (x, std::abs (st.detector[1].process (r)));
                    break;
            }

            env = (x > env) ? att * env + (1.0 - att) * x : rel * env + (1.0 - rel) * x;
        }

        st.env = env + 1.0e-30;   // evita denormales

        const double over = gainToDb (st.env) - (double) p.threshold->load();
        const double range = p.range->load();
        const double ratio = juce::jmax (1.0f, p.ratio->load());
        const double change = over > 0.0 ? std::min (std::abs (range), over * (1.0 - 1.0 / ratio)) : 0.0;
        st.dynGain = (range < 0.0 ? -change : change);
    }
    else
    {
        st.env = 0.0;
        st.dynGain = 0.0;
        for (auto& d : st.detector) d.reset();
    }

    dynGainDb[(size_t) b].store ((float) st.dynGain);

    // --- Filtrado IIR ---------------------------------------------------------
    if (! inIIR)
    {
        st.running = false;
        return;
    }

    // Los filtros sin ganancia (corte de graves o agudos, paso banda...) no pueden "bajar a 0 dB":
    // al encenderlos o apagarlos se funden en 10 ms con la senal directa (antes saltaban: clic)
    const double wTarget = (hasGain || on) ? 1.0 : 0.0;
    if (st.wet < 0.0 || hasGain) st.wet = wTarget;
    const bool shouldRun = hasGain ? (on || std::abs (st.gain) > 0.01) : (on || st.wet > 1.0e-4);
    if (! shouldRun)
    {
        st.running = false;
        st.wet = wTarget;
        return;
    }
    if (! hasGain && ! st.running) st.wet = 0.0;   // entra desde la senal directa

    bool force = false;
    if (! st.running || st.dType != (int) type || st.dSlope != slope || st.dAnalogQ != analogQ)
    {
        if (st.dType != (int) type || st.dSlope != slope || ! st.running)
            st.resetFilters();
        force = true;
        st.running = true;
    }

    const double effGain = st.gain + st.dynGain;

    if (force || std::abs (st.freq - st.dFreq) > 1.0e-4 * st.freq || std::abs (effGain - st.dGain) > 0.005
              || std::abs (st.q - st.dQ) > 1.0e-4 * st.q)
    {
        BandSettings s;
        s.type = type; s.freqHz = st.freq; s.gainDb = effGain; s.q = st.q;
        s.slopeIndex = slope; s.analogQ = analogQ;
        st.design = designBand (s, fs);

        if (st.design.numSections != st.numSections)
            st.resetFilters();
        st.numSections = st.design.numSections;

        for (auto& chFilters : st.filters)
            for (int k = 0; k < st.numSections; ++k)
                chFilters[(size_t) k].c = st.design.sections[(size_t) k];

        st.dType = (int) type; st.dSlope = slope; st.dAnalogQ = analogQ;
        st.dFreq = st.freq; st.dGain = effGain; st.dQ = st.q;
    }

    auto runCascade = [&st] (int channel, double x)
    {
        auto& f = st.filters[(size_t) channel];
        for (int k = 0; k < st.numSections; ++k)
            x = f[(size_t) k].process (x);
        return x;
    };

    const double wStep = 1.0 / (0.01 * fs);
    auto runMix = [&st, &runCascade] (int channel, double x) { const double y = runCascade (channel, x); return st.wet >= 1.0 ? y : x + st.wet * (y - x); };
    for (int i = start; i < start + n; ++i)
    {
        if (st.wet != wTarget) st.wet = wTarget > st.wet ? std::min (wTarget, st.wet + wStep) : std::max (wTarget, st.wet - wStep);
        if (numCh == 1)
        {
            ch[0][i] = (float) runMix (0, ch[0][i]);
            continue;
        }

        const double l = ch[0][i], r = ch[1][i];
        switch (place)
        {
            case Placement::Stereo: ch[0][i] = (float) runMix (0, l); ch[1][i] = (float) runMix (1, r); break;
            case Placement::Left:   ch[0][i] = (float) runMix (0, l); break;
            case Placement::Right:  ch[1][i] = (float) runMix (1, r); break;
            case Placement::Mid:
            {
                const double m = runMix (0, 0.5 * (l + r)), s = 0.5 * (l - r);
                ch[0][i] = (float) (m + s); ch[1][i] = (float) (m - s);
                break;
            }
            case Placement::Side:
            {
                const double m = 0.5 * (l + r), s = runMix (1, 0.5 * (l - r));
                ch[0][i] = (float) (m + s); ch[1][i] = (float) (m - s);
                break;
            }
        }
    }
}

// ----------------------------------------------------------------------------
void TheEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int nCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = nCh; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
    if (nCh == 0)
        return;

    // Bypass, auto-ganancia, delta y medidores (comunes a la coleccion)
    // modo de EQ, tipo de fase y caracter cambian el camino: con fundido, sin clic
    output.requestStructure ({ getEqMode(), apvts.getRawParameterValue (hs::cid::live)->load() > 0.5f ? (int) PhaseMode::ZeroLatency : (int) phaseModeParam->load(), (int) characterParam->load(), juce::roundToInt (apvts.getRawParameterValue (hs::cid::quality)->load()) });
    output.setLatency (computeLatency());
    const bool auditionActive = auditionMix > 0.0f || (auditionedBand() >= 0 && getEqMode() == 0);
    if (auditionActive)
    {
        auditionDry.setSize (2, buffer.getNumSamples(), false, false, true);
        for (int c = 0; c < nCh; ++c) auditionDry.copyFrom (c, 0, buffer, c, 0, buffer.getNumSamples());
    }
    output.process (buffer, nCh, bypassParam->load() > 0.5f, autoGainParam->load() > 0.5f, deltaParam->load() > 0.5f,
                    [this] (juce::AudioBuffer<float>& b) { processInner (b); }, apvts.getRawParameterValue (hs::cid::phase)->load() > 0.5f, juce::roundToInt (apvts.getRawParameterValue (hs::cid::channel)->load()));
    if (auditionActive)
        applyAudition (buffer, nCh);
}

// Escucha de banda: paso banda de 4.o orden (dos secciones) sobre la entrada, en la
// frecuencia y con la anchura de la banda, fundido en ~20 ms para que no haya clics.
// No se aplica latencia: es una herramienta para localizar, no para imprimir.
void TheEQAudioProcessor::applyAudition (juce::AudioBuffer<float>& buffer, int nCh)
{
    const int n = buffer.getNumSamples();
    const double fs = currentSampleRate.load();
    int b = getEqMode() == 0 ? auditionedBand() : -1;
    if (b >= kNumBands) b = -1;
    const float target = b >= 0 ? 1.0f : 0.0f;
    if (b >= 0)
    {
        const auto s = readBandSettings (b);
        double q = 1.2;
        if (s.type == BandType::Bell || s.type == BandType::Notch || s.type == BandType::BandPass || s.type == BandType::BandShelf)
            q = juce::jlimit (0.5, 12.0, s.q);
        const double w0 = 2.0 * kPi * juce::jlimit (20.0, 0.45 * fs, s.freqHz) / fs;
        const auto c = designBandPass (w0, q * 1.3);
        if (b != auditionLast)
            for (auto& ch : auditionBp) for (auto& f : ch) f.reset();
        for (auto& ch : auditionBp) for (auto& f : ch) f.c = c;
        auditionLast = b;
    }
    const float step = 1.0f / (float) juce::jmax (1.0, 0.02 * fs);
    float m = 0.0f;
    for (int c = 0; c < nCh; ++c)
    {
        auto* out = buffer.getWritePointer (c);
        const auto* dry = auditionDry.getReadPointer (c);
        m = auditionMix;
        for (int i = 0; i < n; ++i)
        {
            m = target > m ? juce::jmin (target, m + step) : juce::jmax (target, m - step);
            const double bp = auditionBp[(size_t) c][1].process (auditionBp[(size_t) c][0].process (dry[i]));
            out[i] = (1.0f - m) * out[i] + m * (float) bp;
        }
    }
    auditionMix = m;
    if (auditionMix <= 0.0f) auditionLast = -1;
}

void TheEQAudioProcessor::processInner (juce::AudioBuffer<float>& buffer)
{

    const int numCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = numCh; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    if (numCh == 0)
        return;

    if (const int eqMode = output.structure (0); eqMode != 0)
    {
        processVintage (buffer, numCh, eqMode);
        lastPhaseMode = -1;   // al volver a Vuelo se reinicia la fase lineal
        return;
    }
    lastEqMode = 0;

    const double fs = currentSampleRate.load();
    const auto mode = (PhaseMode) output.structure (1);
    const int character = output.structure (2);
    const bool analogQ = analogQParam->load() > 0.5f;
    const double xover = crossoverParam->load();

    if ((int) mode != lastPhaseMode)
    {
        linearEngine.reset();
        lastPhaseMode = (int) mode;
    }

    // Procesamos en trozos de como mucho maxBlock muestras
    for (int pos = 0; pos < buffer.getNumSamples(); pos += maxBlock)
    {
        const int len = juce::jmin (maxBlock, buffer.getNumSamples() - pos);
        float* chans[2] = { buffer.getWritePointer (0, pos), numCh > 1 ? buffer.getWritePointer (1, pos) : nullptr };

        // Analizador: entrada
        for (int i = 0; i < len; ++i)
            monoScratch[(size_t) i] = numCh > 1 ? 0.5f * (chans[0][i] + chans[1][i]) : chans[0][i];
        analyzerPre.push (monoScratch.data(), len);

        // Bandas IIR (todas en cero latencia; las graves en modo mixto)
        for (int s = 0; s < len; s += subBlock)
        {
            const int n = juce::jmin (subBlock, len - s);
            // Orden fijo, igual que en fase lineal: primero las bandas
            // Estereo/L/R y despues las Mid/Side.
            for (int pass = 0; pass < 2; ++pass)
                for (int b = 0; b < kNumBands; ++b)
                {
                    const auto place = (Placement) (int) bandParams[(size_t) b].placement->load();
                    const bool isMS = numCh > 1 && (place == Placement::Mid || place == Placement::Side);
                    if (isMS != (pass == 1))
                        continue;

                    const double f = bandParams[(size_t) b].freq->load();
                    const bool inIIR = (mode == PhaseMode::ZeroLatency) || (mode == PhaseMode::Mixed && f < xover);
                    processBand (b, bands[(size_t) b], chans, numCh, s, n, inIIR, analogQ, fs);
                }
        }

        juce::dsp::AudioBlock<float> block (chans, (size_t) numCh, (size_t) len);

        // Fase lineal / mixta
        if (mode != PhaseMode::ZeroLatency)
            linearEngine.process (block);

        // Caracter analogico (sobremuestreado x2)
        if (character != (int) Character::Clean)
        {
            const bool hq = output.structure (3) == 1;   // calidad alta: x4
            auto& os = hq ? oversampling4 : oversampling;
            auto& st = hq ? saturator4 : saturator;
            st.setMode (character);
            auto up = os.processSamplesUp (block);
            st.process (up);
            os.processSamplesDown (block);
        }

        // Ganancia de salida con rampa
        const float target = juce::Decibels::decibelsToGain (outputGainParam->load());
        for (int c = 0; c < numCh; ++c)
        {
            const float step = (target - outGainSmoothed) / (float) len;
            float g = outGainSmoothed;
            for (int i = 0; i < len; ++i) { g += step; chans[c][i] *= g; }
        }
        outGainSmoothed = target;

        // Analizador: salida
        for (int i = 0; i < len; ++i)
            monoScratch[(size_t) i] = numCh > 1 ? 0.5f * (chans[0][i] + chans[1][i]) : chans[0][i];
        analyzerPost.push (monoScratch.data(), len);
    }

    checkLatency();
}

// Si la latencia cambia (modo de fase, caracter o modo de EQ), se avisa al DAW
void TheEQAudioProcessor::checkLatency()
{
    const int lat = computeLatency();
    if (lat != reportedLatency.load() && lat != wantedLatency.load())
    {
        wantedLatency.store (lat);
        triggerAsyncUpdate();
    }
}

// ----------------------------------------------------------------------------
//  Modos Pulso y Lancaster: cadena de secciones + saturacion propia del modo
// ----------------------------------------------------------------------------
void TheEQAudioProcessor::processVintage (juce::AudioBuffer<float>& buffer, int numCh, int eqMode)
{
    const double fs = currentSampleRate.load();
    const bool pulso = eqMode == 1;
    const auto target = pulso ? vintage::pulso::design (apvts, fs) : vintage::lancaster::design (apvts, fs);
    const float outDb = pulso ? vintage::pulso::outputDb (apvts) : vintage::lancaster::outputDb (apvts);

    if (eqMode != lastEqMode)
    {
        vChain.reset (target);
        vOutGain = juce::Decibels::decibelsToGain (outDb);
        lastEqMode = eqMode;
    }

    for (int pos = 0; pos < buffer.getNumSamples(); pos += maxBlock)
    {
        const int len = juce::jmin (maxBlock, buffer.getNumSamples() - pos);
        float* chans[2] = { buffer.getWritePointer (0, pos), numCh > 1 ? buffer.getWritePointer (1, pos) : nullptr };

        for (int i = 0; i < len; ++i)
            monoScratch[(size_t) i] = numCh > 1 ? 0.5f * (chans[0][i] + chans[1][i]) : chans[0][i];
        analyzerPre.push (monoScratch.data(), len);

        vChain.process (chans, numCh, len, target);

        juce::dsp::AudioBlock<float> block (chans, (size_t) numCh, (size_t) len);
        vSat.setHighQuality (output.structure (3) == 1);
        if (pulso) vSat.process (block, vintage::pulso::saturation (apvts), vintage::pulso::saturationBias());
        else       vSat.process (block, vintage::lancaster::saturation (apvts), vintage::lancaster::saturationBias(), 3.5);

        const float tg = juce::Decibels::decibelsToGain (outDb);
        const float step = (tg - vOutGain) / (float) len;
        for (int c = 0; c < numCh; ++c)
        {
            float g = vOutGain;
            for (int i = 0; i < len; ++i) { g += step; chans[c][i] *= g; }
        }
        vOutGain = tg;

        for (int i = 0; i < len; ++i)
            monoScratch[(size_t) i] = numCh > 1 ? 0.5f * (chans[0][i] + chans[1][i]) : chans[0][i];
        analyzerPost.push (monoScratch.data(), len);
    }
    checkLatency();
}

// ----------------------------------------------------------------------------
juce::AudioProcessorEditor* TheEQAudioProcessor::createEditor()
{
    return new TheEQAudioProcessorEditor (*this);
}

void TheEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void TheEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            hs::replaceStateExact (apvts, juce::ValueTree::fromXml (*xml));
}

#ifndef HEQ_TESTS
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TheEQAudioProcessor();
}
#endif
