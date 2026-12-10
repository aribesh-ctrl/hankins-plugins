#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "FilterDesign.h"
#include "Parameters.h"
#include "LinearPhaseEngine.h"
#include "Saturator.h"
#include "Analyzer.h"
#include "HSCommon.h"
#include "VintageEQ.h"

// ============================================================================
//  The EQ, by Hankins Studio
//  Procesador de audio: 8 bandas, dinamica por banda, fase cero/lineal/mixta
//  y modos de caracter analogico.
// ============================================================================

class TheEQAudioProcessor : public juce::AudioProcessor,
                            private juce::Timer,
                            private juce::AsyncUpdater
{
public:
    TheEQAudioProcessor();
    ~TheEQAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vuelo EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return presets->getNumPrograms(); }
    int getCurrentProgram() override { return presets->getCurrentProgram(); }
    void setCurrentProgram (int i) override { if (i != presets->getCurrentProgram()) presets->loadProgram (i); }
    const juce::String getProgramName (int i) override { return presets->getProgramName (i); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (hs::cid::bypass); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Para la interfaz ----------------------------------------------------
    juce::AudioProcessorValueTreeState apvts;
    AnalyzerFifo analyzerPre, analyzerPost;
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;
    std::array<std::atomic<float>, heq::kNumBands> dynGainDb {};
    double getSampleRateSafe() const noexcept { return currentSampleRate.load(); }
    int getReportedLatency() const noexcept { return reportedLatency.load(); }

    // Ajustes actuales de una banda leidos de los parametros (hilo de mensajes)
    heq::BandSettings readBandSettings (int band) const;
    bool isBandOn (int band) const;

    // Modo de ecualizador: 0 = Vuelo, 1 = Pulso, 2 = Lancaster
    int getEqMode() const noexcept { return juce::roundToInt (eqModeParam->load()); }

    // Escucha de banda (como Pro-Q): clic derecho mantenido en un nodo (listenBand)
    // o boton SOLO del panel (soloBand). Se oye solo la zona de la banda: paso banda
    // sobre la entrada, centrado en su frecuencia y con su anchura. -1 = nadie.
    std::atomic<int> listenBand { -1 }, soloBand { -1 };
    int auditionedBand() const noexcept { const int l = listenBand.load(); return l >= 0 ? l : soloBand.load(); }

    // Para las pruebas: recalcula los kernels de fase lineal al momento
    void rebuildLinearPhaseNow() { rebuildLinearPhase (true); }

private:
    static constexpr int subBlock = 32;

    struct BandState
    {
        std::array<std::array<heq::Biquad, heq::kMaxSections>, 2> filters {};
        std::array<heq::Biquad, 2> detector {};
        heq::BandDesign design;
        int numSections = 0;

        // Valores suavizados
        double freq = 1000.0, gain = 0.0, q = 1.0;
        bool initialised = false;

        // Ultimo diseno aplicado
        double dFreq = -1.0, dGain = 1.0e9, dQ = -1.0;
        int dType = -1, dSlope = -1;
        bool dAnalogQ = false;

        bool running = false;          // procesando en la cadena IIR
        double wet = -1.0;             // filtros sin ganancia (corte, paso...): encender/apagar con fundido
        double env = 0.0;              // envolvente del detector (lineal)
        double dynGain = 0.0;          // dB
        double detFreq = -1.0, detQ = -1.0; int detType = -1;

        void resetFilters()
        {
            for (auto& ch : filters) for (auto& f : ch) f.reset();
        }
    };

    void processInner (juce::AudioBuffer<float>&);
    void processVintage (juce::AudioBuffer<float>&, int numCh, int eqMode);
    void checkLatency();
    void timerCallback() override;
    void handleAsyncUpdate() override;
    void rebuildLinearPhase (bool force);
    void updateLatency();
    int computeLatency() const;

    void processBand (int b, BandState& st, float* const* ch, int numCh, int start, int n,
                      bool inIIR, bool analogQ, double fs);

    std::array<heq::BandParamPointers, heq::kNumBands> bandParams;
    std::atomic<float>* phaseModeParam = nullptr;
    std::atomic<float>* resolutionParam = nullptr;
    std::atomic<float>* crossoverParam = nullptr;
    std::atomic<float>* characterParam = nullptr;
    std::atomic<float>* analogQParam = nullptr;
    std::atomic<float>* outputGainParam = nullptr;
    std::atomic<float>* eqModeParam = nullptr;
    std::atomic<float>* bypassParam = nullptr, * autoGainParam = nullptr, * deltaParam = nullptr;

    std::array<BandState, heq::kNumBands> bands;
    heq::LinearPhaseEngine linearEngine;
    heq::Saturator saturator, saturator4;
    vintage::ChainProcessor vChain;
    vintage::Saturation vSat;
    int lastEqMode = -1;
    float vOutGain = 1.0f;
    juce::dsp::Oversampling<float> oversampling { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    juce::dsp::Oversampling<float> oversampling4 { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };   // calidad alta

    std::atomic<double> currentSampleRate { 44100.0 };
    int maxBlock = 512;
    int lastPhaseMode = -1;
    float outGainSmoothed = 1.0f;

    std::atomic<int> reportedLatency { 0 }, wantedLatency { 0 };
    std::vector<float> monoScratch;
    juce::AudioBuffer<float> auditionDry;
    std::array<std::array<heq::Biquad, 2>, 2> auditionBp {};
    int auditionLast = -1;
    float auditionMix = 0.0f;
    void applyAudition (juce::AudioBuffer<float>&, int nCh);

    // Estado del ultimo kernel de fase lineal enviado
    std::vector<float> lastLinearSnapshot;
    int lastResolution = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TheEQAudioProcessor)
};
