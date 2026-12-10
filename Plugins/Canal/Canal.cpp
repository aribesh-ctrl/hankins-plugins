// ============================================================================
//  Canal Hankins CH, by Hankins Studio
//  Tira de canal con los motores de la coleccion, en el orden de una consola:
//   1) PUERTA: expansor/puerta sencillo con histeresis.
//   2) EQ LANCASTER: la de Vuelo EQ (1073 / 1084 / 1081) con su saturacion.
//   3) COMPRESOR: el motor de Cabina (estilos Limpio, Clasico, Opto, Vocal...).
//   4) DE-ESSER: banda de agudos que baja solo cuando sobresale.
//   El orden EQ / compresor se puede invertir (como en las consolas).
//   Abre en blanco: puerta en 0 dB de reduccion, EQ plana, compresor con
//   umbral a 0 dB y de-esser a 0 dB.
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "LancasterMode.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;
namespace la = vintage::lancaster;

namespace ids
{
    static const juce::String gateThr { "ch_gate_thr" }, gateRange { "ch_gate_range" }, gateRel { "ch_gate_rel" },
        compThr { "ch_comp_thr" }, compRatio { "ch_comp_ratio" }, compAtt { "ch_comp_att" }, compRel { "ch_comp_rel" },
        compStyle { "ch_comp_style" }, compMakeup { "ch_comp_makeup" },
        dsFreq { "ch_ds_freq" }, dsAmount { "ch_ds_amount" }, order { "ch_order" };
}
static const juce::Colour kGate = theme::bandColour (4), kComp = theme::bandColour (5), kDs = theme::bandColour (7);

static juce::AudioProcessorValueTreeState::ParameterLayout canalLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto db = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto ms = AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return v < 10 ? heq::theme::num (v, 1) + " ms" : String (roundToInt (v)) + " ms"; });
    auto skew = [] (float lo, float hi, float c) { NormalisableRange<float> r (lo, hi, 0.01f); r.setSkewForCentre (c); return r; };
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gateThr, 1 }, T ("Puerta: umbral"), NormalisableRange<float> (-80, 0, 0.1f), -50.0f, db));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gateRange, 1 }, T ("Puerta: reducción"), NormalisableRange<float> (0, 60, 0.1f), 0.0f, db));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gateRel, 1 }, T ("Puerta: cierre"), skew (10, 1000, 120), 120.0f, ms));
    la::addParams (l);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::compThr, 1 }, T ("Compresor: umbral"), NormalisableRange<float> (-50, 0, 0.1f), 0.0f, db));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::compRatio, 1 }, T ("Compresor: ratio"), skew (1, 20, 4), 4.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + ":1"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::compAtt, 1 }, T ("Compresor: ataque"), skew (0.1f, 100, 10), 10.0f, ms));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::compRel, 1 }, T ("Compresor: release"), skew (10, 2000, 150), 150.0f, ms));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::compStyle, 1 }, T ("Compresor: estilo"),
             StringArray { "Limpio", T ("Clásico"), "Opto", "Vocal", "Bus", "Punch", "Bombeo" }, 0));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::compMakeup, 1 }, T ("Compresor: ganancia"), NormalisableRange<float> (-6, 24, 0.01f), 0.0f, db));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::dsFreq, 1 }, T ("De-esser: frecuencia"), skew (3000, 12000, 6000), 6500.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v / 1000.0f, 1) + " kHz"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::dsAmount, 1 }, T ("De-esser: cantidad"), NormalisableRange<float> (0, 12, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::order, 1 }, T ("Orden"), StringArray { T ("EQ primero"), T ("Compresor primero") }, 0));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> canalPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Indices del 1073: filtro 1=50 2=80 3=160 4=300 Hz; graves 0=35 1=60 2=110 3=220 Hz;
    // medios 0=360 1=700 2=1,6k 3=3,2k 4=4,8k 5=7,2k; agudos 0=8k 1=10k 2=12k 3=16k.
    // Estilos: 0 Limpio, 1 Clasico, 2 Opto, 3 Vocal, 4 Bus, 5 Punch, 6 Bombeo.
    // Dinamica de partida de las guias de compresion (Music Guy Mixing, Sound On Sound):
    // bombo 5:1, 15 ms / 40 ms; caja 6:1, 5 ms / 80 ms; toms 5:1, 5 ms / 45 ms; bajo 8:1, 20 ms / 50 ms;
    // guitarra electrica 3:1, 4 ms / 50 ms; acustica 4:1, 12 ms / 50 ms; piano 3:1, 5 ms / 50 ms;
    // voz tipo 1176 8:1, 10 ms / 50 ms u opto suave. Sibilancia: 3-6 kHz hombre, 5-8 kHz mujer.
    const auto hi = la::ids::hi73;
    return {
        P ("Instrumento/Voz", "Voz principal",           { { la::ids::hpf, 2 }, { la::ids::midF, 3 }, { la::ids::midG, 2 }, { la::ids::hiG, 3 }, { hi, 2 },
                                                           { compThr, -20 }, { compRatio, 3 }, { compStyle, 3 }, { compMakeup, 4 }, { dsAmount, 5 }, { la::ids::drive, 15 } }),
        P ("Instrumento/Voz", "Voz al frente (tipo 1176)", { { la::ids::hpf, 3 }, { la::ids::midF, 4 }, { la::ids::midG, 3 }, { la::ids::hiG, 2 }, { hi, 3 },
                                                           { compThr, -26 }, { compRatio, 8 }, { compAtt, 10 }, { compRel, 50 }, { compStyle, 1 }, { compMakeup, 7 }, { dsAmount, 6 }, { dsFreq, 6500 } }),
        P ("Instrumento/Voz", "Voz suave (opto)",       { { la::ids::hpf, 2 }, { la::ids::loF, 3 }, { la::ids::loG, 1.5f }, { la::ids::hiG, 2 }, { hi, 2 },
                                                           { compThr, -16 }, { compRatio, 3 }, { compStyle, 2 }, { compMakeup, 2 }, { dsAmount, 3 } }),
        P ("Instrumento/Voz", "Voz hablada (podcast)",  { { gateThr, -48 }, { gateRange, 12 }, { la::ids::hpf, 2 }, { la::ids::midF, 2 }, { la::ids::midG, 2 },
                                                           { compThr, -24 }, { compRatio, 4 }, { compStyle, 3 }, { compMakeup, 6 }, { dsAmount, 4 }, { dsFreq, 5000 } }),
        P ("Instrumento/Coros", "Coros pegados",        { { la::ids::hpf, 3 }, { la::ids::midF, 0 }, { la::ids::midG, -3 }, { la::ids::hiG, 3 }, { hi, 3 },
                                                           { compThr, -24 }, { compRatio, 4 }, { compAtt, 15 }, { compStyle, 2 }, { compMakeup, 4 }, { dsAmount, 6 } }),
        P ("Instrumento/Coros", "Coros detrás",          { { la::ids::hpf, 3 }, { la::ids::midF, 3 }, { la::ids::midG, -2 }, { hi, 1 },
                                                           { compThr, -20 }, { compRatio, 3 }, { compStyle, 2 }, { compMakeup, 2 }, { dsAmount, 7 } }),
        P ("Instrumento/Coros", "Dobles de estribillo",  { { la::ids::hpf, 3 }, { la::ids::midF, 1 }, { la::ids::midG, -2 }, { la::ids::hiG, 4 }, { hi, 3 },
                                                           { compThr, -28 }, { compRatio, 6 }, { compAtt, 5 }, { compStyle, 1 }, { compMakeup, 6 }, { dsAmount, 8 } }),
        P ("Instrumento/Bombo", "Bombo de consola",       { { gateThr, -35 }, { gateRange, 30 }, { gateRel, 150 }, { la::ids::loG, 4 }, { la::ids::midF, 0 }, { la::ids::midG, -4 }, { la::ids::hiG, 3 },
                                                           { compThr, -18 }, { compRatio, 5 }, { compAtt, 15 }, { compRel, 40 }, { compStyle, 5 }, { compMakeup, 3 } }),
        P ("Instrumento/Bombo", "Corto y seco",          { { gateThr, -30 }, { gateRange, 40 }, { gateRel, 80 }, { la::ids::loF, 1 }, { la::ids::loG, 3 }, { la::ids::midF, 0 }, { la::ids::midG, -5 },
                                                           { compThr, -16 }, { compRatio, 6 }, { compAtt, 20 }, { compRel, 40 }, { compStyle, 0 }, { compMakeup, 3 } }),
        P ("Instrumento/Bombo", "Gordo y largo",          { { la::ids::loF, 1 }, { la::ids::loG, 5 }, { la::ids::midF, 0 }, { la::ids::midG, -3 }, { la::ids::drive, 30 },
                                                           { compThr, -20 }, { compRatio, 4 }, { compAtt, 25 }, { compRel, 120 }, { compStyle, 1 }, { compMakeup, 3 } }),
        P ("Instrumento/Caja", "Caja con cuerpo",        { { gateThr, -32 }, { gateRange, 20 }, { la::ids::loF, 3 }, { la::ids::loG, 2 }, { la::ids::midF, 4 }, { la::ids::midG, 3 },
                                                           { compThr, -16 }, { compRatio, 6 }, { compAtt, 5 }, { compRel, 80 }, { compStyle, 1 }, { compMakeup, 3 } }),
        P ("Instrumento/Caja", "Chasquido",              { { gateThr, -30 }, { gateRange, 25 }, { gateRel, 100 }, { la::ids::hpf, 2 }, { la::ids::midF, 4 }, { la::ids::midG, 4 },
                                                           { compThr, -14 }, { compRatio, 4 }, { compAtt, 15 }, { compRel, 60 }, { compStyle, 5 }, { compMakeup, 2 } }),
        P ("Instrumento/Caja", "Aplastada (bordonero)",  { { la::ids::loF, 3 }, { la::ids::loG, 3 }, { la::ids::drive, 35 },
                                                           { compThr, -26 }, { compRatio, 10 }, { compAtt, 1 }, { compRel, 60 }, { compStyle, 1 }, { compMakeup, 8 } }),
        P ("Instrumento/Toms", "Toms limpios",           { { gateThr, -34 }, { gateRange, 25 }, { gateRel, 250 }, { la::ids::loF, 2 }, { la::ids::loG, 3 }, { la::ids::midF, 0 }, { la::ids::midG, -3 },
                                                           { compThr, -18 }, { compRatio, 5 }, { compAtt, 5 }, { compRel, 45 }, { compStyle, 0 }, { compMakeup, 3 } }),
        P ("Instrumento/Toms", "Toms con ataque",        { { gateThr, -32 }, { gateRange, 20 }, { gateRel, 300 }, { la::ids::midF, 4 }, { la::ids::midG, 3 },
                                                           { compThr, -16 }, { compRatio, 4 }, { compAtt, 20 }, { compRel, 80 }, { compStyle, 5 }, { compMakeup, 3 } }),
        P ("Instrumento/Toms", "Tom base enorme",        { { gateThr, -36 }, { gateRange, 20 }, { gateRel, 400 }, { la::ids::loF, 1 }, { la::ids::loG, 4 }, { la::ids::midF, 0 }, { la::ids::midG, -4 },
                                                           { compThr, -18 }, { compRatio, 4 }, { compAtt, 10 }, { compRel, 120 }, { compStyle, 1 }, { compMakeup, 3 } }),
        P ("Instrumento/Bajo", "Bajo firme",             { { la::ids::hpf, 1 }, { la::ids::loG, 3 }, { la::ids::midF, 1 }, { la::ids::midG, 2 },
                                                           { compThr, -24 }, { compRatio, 8 }, { compAtt, 20 }, { compRel, 50 }, { compStyle, 2 }, { compMakeup, 6 }, { la::ids::drive, 25 } }),
        P ("Instrumento/Bajo", "Bajo con púa",           { { la::ids::hpf, 1 }, { la::ids::loF, 2 }, { la::ids::loG, 2 }, { la::ids::midF, 2 }, { la::ids::midG, 3 },
                                                           { compThr, -20 }, { compRatio, 6 }, { compAtt, 8 }, { compRel, 60 }, { compStyle, 1 }, { compMakeup, 4 } }),
        P ("Instrumento/Bajo", "Slap",                   { { la::ids::hpf, 1 }, { la::ids::loG, 2 }, { la::ids::midF, 0 }, { la::ids::midG, -3 }, { la::ids::hiG, 2 }, { hi, 0 },
                                                           { compThr, -22 }, { compRatio, 10 }, { compAtt, 2 }, { compRel, 60 }, { compStyle, 5 }, { compMakeup, 6 } }),
        P ("Instrumento/Bajo", "Redondo (dub)",          { { la::ids::loF, 1 }, { la::ids::loG, 4 }, { la::ids::hiG, -4 }, { hi, 0 },
                                                           { compThr, -18 }, { compRatio, 4 }, { compAtt, 30 }, { compRel, 200 }, { compStyle, 2 }, { compMakeup, 3 }, { la::ids::drive, 20 } }),
        P ("Instrumento/Guitarra eléctrica", "Eléctrica al frente", { { la::ids::hpf, 2 }, { la::ids::midF, 4 }, { la::ids::midG, 3 }, { compThr, -14 }, { compRatio, 3 }, { compStyle, 1 }, { compMakeup, 2 } }),
        P ("Instrumento/Guitarra eléctrica", "Rítmica distorsionada", { { la::ids::hpf, 3 }, { la::ids::midF, 0 }, { la::ids::midG, -3 }, { la::ids::hiG, -2 }, { hi, 0 },
                                                           { compThr, -10 }, { compRatio, 2 }, { compAtt, 10 }, { compStyle, 0 }, { compMakeup, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Limpia con pegada", { { la::ids::hpf, 2 }, { la::ids::hiG, 3 }, { hi, 1 },
                                                           { compThr, -20 }, { compRatio, 6 }, { compAtt, 4 }, { compRel, 50 }, { compStyle, 1 }, { compMakeup, 4 } }),
        P ("Instrumento/Guitarra acústica", "Acústica brillante", { { la::ids::hpf, 2 }, { la::ids::midF, 1 }, { la::ids::midG, -2 }, { la::ids::hiG, 4 },
                                                           { compThr, -18 }, { compRatio, 4 }, { compAtt, 12 }, { compRel, 50 }, { compStyle, 2 }, { compMakeup, 3 } }),
        P ("Instrumento/Guitarra acústica", "Rasgueo en la mezcla", { { la::ids::hpf, 3 }, { la::ids::midF, 0 }, { la::ids::midG, -3 }, { la::ids::hiG, 3 }, { hi, 3 },
                                                           { compThr, -22 }, { compRatio, 5 }, { compAtt, 10 }, { compRel, 50 }, { compStyle, 0 }, { compMakeup, 4 } }),
        P ("Instrumento/Guitarra acústica", "Punteo con cuerpo", { { la::ids::hpf, 1 }, { la::ids::loF, 2 }, { la::ids::loG, 1.5f }, { la::ids::hiG, 2 },
                                                           { compThr, -16 }, { compRatio, 3 }, { compAtt, 15 }, { compRel, 80 }, { compStyle, 2 }, { compMakeup, 2 } }),
        P ("Instrumento/Piano", "Piano claro",            { { la::ids::hpf, 1 }, { la::ids::midF, 0 }, { la::ids::midG, -2 }, { la::ids::hiG, 2 },
                                                           { compThr, -18 }, { compRatio, 3 }, { compAtt, 5 }, { compRel, 50 }, { compStyle, 2 }, { compMakeup, 3 } }),
        P ("Instrumento/Piano", "Piano pop",              { { la::ids::hpf, 2 }, { la::ids::midF, 1 }, { la::ids::midG, -2 }, { la::ids::hiG, 4 }, { hi, 3 },
                                                           { compThr, -22 }, { compRatio, 4 }, { compAtt, 5 }, { compRel, 40 }, { compStyle, 1 }, { compMakeup, 4 } }),
        P ("Instrumento/Piano", "Piano de balada",        { { la::ids::loF, 2 }, { la::ids::loG, 1.5f }, { la::ids::hiG, 1 }, { la::ids::drive, 15 },
                                                           { compThr, -14 }, { compRatio, 2 }, { compAtt, 20 }, { compRel, 150 }, { compStyle, 2 }, { compMakeup, 1.5f } }),
        P ("Instrumento/Metales", "Sección",              { { la::ids::hpf, 2 }, { la::ids::midF, 2 }, { la::ids::midG, 2 }, { compThr, -18 }, { compRatio, 4 }, { compAtt, 10 }, { compStyle, 1 }, { compMakeup, 3 } }),
        P ("Instrumento/Metales", "Menos estridente",     { { la::ids::hpf, 2 }, { la::ids::midF, 3 }, { la::ids::midG, -3 }, { compThr, -16 }, { compRatio, 3 }, { compStyle, 2 }, { compMakeup, 2 }, { dsAmount, 4 }, { dsFreq, 3500 } }),
        P ("Instrumento/Metales", "Saxo",                 { { la::ids::hpf, 1 }, { la::ids::loF, 3 }, { la::ids::loG, 1.5f }, { la::ids::midF, 3 }, { la::ids::midG, -1.5f },
                                                           { compThr, -20 }, { compRatio, 4 }, { compAtt, 8 }, { compStyle, 2 }, { compMakeup, 3 } }),
        P ("Tarea/Grabar", "Toma limpia para grabar",    { { la::ids::hpf, 1 }, { compThr, -12 }, { compRatio, 2 }, { compAtt, 20 }, { compStyle, 0 }, { compMakeup, 1 } }),
        P ("Tarea/Grabar", "Voz en directo (seguridad)", { { la::ids::hpf, 2 }, { compThr, -10 }, { compRatio, 4 }, { compAtt, 5 }, { compStyle, 0 }, { compMakeup, 2 } }),
        P ("Tarea/Clase", "Cadena de ejemplo (clase)",   { { gateThr, -45 }, { gateRange, 15 }, { la::ids::hpf, 2 }, { la::ids::midG, 2 }, { compThr, -20 }, { compRatio, 4 }, { compMakeup, 4 }, { dsAmount, 4 } }),
        P ("Tarea/Clase", "Solo la puerta",              { { gateThr, -40 }, { gateRange, 30 } }),
        P ("Tarea/Clase", "Solo el compresor",           { { compThr, -20 }, { compRatio, 4 }, { compMakeup, 4 } }),
        P ("Tarea/Mezcla", "Compresor antes de la EQ",   { { order, 1 }, { compThr, -18 }, { compRatio, 4 }, { compStyle, 2 }, { compMakeup, 3 }, { la::ids::hiG, 3 }, { la::ids::loG, 2 } }),
        P ("Tarea/Mezcla", "Color de consola",           { { la::ids::drive, 40 }, { compThr, -10 }, { compRatio, 2 }, { compStyle, 1 }, { compMakeup, 1 } }),
        P ("Tarea/Mezcla", "Quitar sibilancia",          { { dsAmount, 6 }, { dsFreq, 6500 } }),
    };
}

// ============================================================================
class CanalProcessor : public hs::PluginBase
{
public:
    CanalProcessor() : PluginBase (canalLayout(), "Canal", canalPresets(), "Canal Hankins CH") {}
    bool supportsQuality() const override { return true; }
    void requestStructure() override { output.requestStructure ({ iv (ids::order), 0, iv (hs::cid::quality) }); }

    void prepare (double sr, int maxBlock, int nCh) override
    {
        sat.prepare (sr, juce::jmax (512, maxBlock), nCh);
        mono.assign ((size_t) juce::jmax (512, maxBlock), 0.0f);
        comp.prepare (sr);
        resetState();
    }
    void resetState() override
    {
        comp.reset();
        chain.reset (la::design (apvts, fs));
        gateEnv = 0; gateGain = 1; gateHold = 0; dsEnvB = dsEnvF = 0; dsG = 1;
        for (auto& c : dsHp) for (auto& f : c) f.reset();
        lastDsFreq = -1; outGainS = -1; makeS = -1;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        sat.setHighQuality (output.structure (2) == 1);
        float* ch[2] { buffer.getWritePointer (0), nCh > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };
        float pin = 0; for (int c = 0; c < nCh; ++c) pin = std::max (pin, buffer.getMagnitude (c, 0, n));
        pushMono (analyzerPre, ch, nCh, n);

        // 1) Puerta (expansor con histeresis, 0,5 ms de apertura)
        const double gThr = v (ids::gateThr), floorG = dyn::dbToGain (-v (ids::gateRange));
        const double atk = 1.0 - std::exp (-1.0 / (0.0005 * fs)), rel = std::exp (-1.0 / (v (ids::gateRel) * 0.001 * fs)), envRel = std::exp (-1.0 / (0.01 * fs));
        const int holdS = (int) (0.02 * fs);
        float gMin = 1;
        for (int i = 0; i < n; ++i)
        {
            double a = 0; for (int c = 0; c < nCh; ++c) a = std::max (a, (double) std::abs (ch[c][i]));
            gateEnv = a > gateEnv ? a : envRel * gateEnv;
            const double eDb = dyn::gainToDb (gateEnv + 1e-9);
            if (eDb > gThr) gateHold = holdS; else if (eDb > gThr - 4.0 && gateHold > 0) gateHold = std::max (gateHold, holdS / 2);
            if (gateHold > 0) { --gateHold; gateGain += (1.0 - gateGain) * atk; }
            else gateGain = floorG + (gateGain - floorG) * rel;
            const float gg = (float) gateGain;
            for (int c = 0; c < nCh; ++c) ch[c][i] *= gg;
            gMin = std::min (gMin, gg);
        }

        // 2) y 3) EQ y compresor en el orden elegido
        const bool compFirst = output.structure (0) == 1;
        auto doEq = [&]
        {
            chain.process (ch, nCh, n, la::design (apvts, fs));
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) n);
            sat.process (block, la::saturation (apvts), la::saturationBias(), 3.5);
        };
        float grMax = 0;
        auto doComp = [&]
        {
            dyn::cabina::Params p;
            p.thr = v (ids::compThr) > -0.05f ? 30.0 : v (ids::compThr);   // sin umbral: solo la ganancia
            p.ratio = v (ids::compRatio); p.attMs = v (ids::compAtt); p.relMs = v (ids::compRel); p.style = iv (ids::compStyle);
            const double makeT = dyn::dbToGain (v (ids::compMakeup));
            if (makeS < 0) makeS = makeT;
            const double mk = 1.0 - std::exp (-1.0 / (0.02 * fs));
            for (int i = 0; i < n; ++i)
            {
                const double gr = comp.process (ch[0][i], ch[nCh > 1 ? 1 : 0][i], p);
                makeS += (makeT - makeS) * mk;
                const float g = (float) (dyn::dbToGain (-gr) * makeS);
                for (int c = 0; c < nCh; ++c) ch[c][i] *= g;
                grMax = std::max (grMax, (float) gr);
            }
        };
        // umbral a 0 dB y sin ganancia: en blanco. Sigue activo mientras la ganancia suavizada no haya vuelto a 0 dB
        // (antes se apagaba al cruzar 0 dB y al volver arrancaba con una ganancia vieja: salto de hasta 20 dB)
        const bool compOn = v (ids::compThr) < -0.05f || std::abs (v (ids::compMakeup)) > 0.005f || (makeS > 0 && std::abs (makeS - 1.0) > 1e-4) || compGrLast > 0.01f;   // tambien hasta que suelte la compresion
        auto comp1 = [&] { if (compOn) doComp(); };
        if (compFirst) { comp1(); doEq(); } else { doEq(); comp1(); }
        compGrLast = compOn ? grMax : 0.0f;

        // 4) De-esser: detecta la banda de agudos frente al total; baja solo esa banda
        const double dsAmt = v (ids::dsAmount), fds = v (ids::dsFreq);
        if (std::abs (fds - lastDsFreq) > 1.0) { for (auto& c : dsHp) { c[0].highPass (fds, fs); c[1].highPass (fds, fs); } lastDsFreq = fds; }
        const double dA = 1.0 - std::exp (-1.0 / (0.0015 * fs)), dR = std::exp (-1.0 / (0.04 * fs)), gR = 1.0 - std::exp (-1.0 / (0.03 * fs));
        float dsMax = 0;
        for (int i = 0; i < n; ++i)
        {
            double band[2] {}, eb = 0, ef = 0;
            for (int c = 0; c < nCh; ++c)
            {
                const double x = ch[c][i];
                band[c] = dsHp[(size_t) c][1].process (dsHp[(size_t) c][0].process (x));
                eb = std::max (eb, std::abs (band[c])); ef = std::max (ef, std::abs (x));
            }
            dsEnvB = eb > dsEnvB ? dsEnvB + (eb - dsEnvB) * dA : dsEnvB * dR;
            dsEnvF = ef > dsEnvF ? dsEnvF + (ef - dsEnvF) * dA : dsEnvF * dR;
            // la banda sobresale si se acerca al total: cuanto mas, mas reduccion (hasta "cantidad")
            const double ratioDb = dyn::gainToDb (dsEnvB + 1e-9) - dyn::gainToDb (dsEnvF + 1e-9);   // <= 0
            const double over = juce::jlimit (0.0, 1.0, (ratioDb + 9.0) / 6.0);
            const double target = dyn::dbToGain (-dsAmt * over);
            dsG += (target - dsG) * (target < dsG ? dA * 4 : gR);
            for (int c = 0; c < nCh; ++c) ch[c][i] = (float) (ch[c][i] - (1.0 - dsG) * band[c]);
            dsMax = std::max (dsMax, (float) dyn::gainToDb (1.0 / dsG));
        }

        // Salida
        const float outT = (float) dyn::dbToGain (la::outputDb (apvts));
        if (outGainS < 0) outGainS = outT;
        const float step = (outT - outGainS) / (float) n;
        for (int c = 0; c < nCh; ++c) { float g = outGainS; for (int i = 0; i < n; ++i) { g += step; ch[c][i] *= g; } }
        outGainS = outT;

        pushMono (analyzerPost, ch, nCh, n);
        float pout = 0; for (int c = 0; c < nCh; ++c) pout = std::max (pout, buffer.getMagnitude (c, 0, n));
        accIn = std::max (accIn, pin); accOut = std::max (accOut, pout);
        accGate = std::max (accGate, (float) dyn::gainToDb (1.0 / std::max (1e-6f, gMin))); accComp = std::max (accComp, grMax); accDs = std::max (accDs, dsMax);
        accN += n;
        if (accN >= (int) (0.03 * fs))
        {
            meters.gate = accGate; meters.comp = accComp; meters.ds = accDs; meters.in = accIn; meters.out = accOut;
            accN = 0; accGate = accComp = accDs = accIn = accOut = 0;
        }
    }

    // Espectro de entrada (antes de la tira) y de salida (despues de todo), para la pantalla
    AnalyzerFifo analyzerPre, analyzerPost;
    double sampleRateNow() const { return fs; }

    struct Meters { std::atomic<float> gate { 0 }, comp { 0 }, ds { 0 }, in { 0 }, out { 0 }; } meters;
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Canal Hankins CH"; }

private:
    void pushMono (AnalyzerFifo& f, float* const* ch, int nCh, int n)
    {
        for (int pos = 0; pos < n; pos += (int) mono.size())
        {
            const int len = juce::jmin ((int) mono.size(), n - pos);
            for (int i = 0; i < len; ++i) mono[(size_t) i] = nCh > 1 ? 0.5f * (ch[0][pos + i] + ch[1][pos + i]) : ch[0][pos + i];
            f.push (mono.data(), len);
        }
    }
    std::vector<float> mono = std::vector<float> (512, 0.0f);
    vintage::ChainProcessor chain;
    vintage::Saturation sat;
    dyn::cabina::Engine comp;
    std::array<std::array<dyn::Biquad, 2>, 2> dsHp;
    float compGrLast = 0.0f;
    double gateEnv = 0, gateGain = 1, dsEnvB = 0, dsEnvF = 0, dsG = 1, lastDsFreq = -1, makeS = -1;
    int gateHold = 0, accN = 0;
    float outGainS = -1, accGate = 0, accComp = 0, accDs = 0, accIn = 0, accOut = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CanalProcessor)
};

// ============================================================================
// Pantalla: curva de la EQ (la misma vista que Vuelo EQ) y, a la derecha,
// lo que hace cada etapa de dinamica.
class CanalDisplay : public juce::Component, private juce::Timer
{
public:
    explicit CanalDisplay (CanalProcessor& p) : proc (p),
        curve ([&s = p.apvts] { return la::design (s, 48000.0); }, la::parts())
    {
        curve.setAnalyzers (&p.analyzerPre, &p.analyzerPost, [&p] { return p.sampleRateNow(); });
        addAndMakeVisible (curve);
        setOpaque (true); plane = theme::plane(); startTimerHz (30);
    }
    ~CanalDisplay() override { stopTimer(); }
    void resized() override { curve.setBounds (getLocalBounds().withTrimmedRight (240)); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withTrimmedLeft ((float) getWidth() - 240);
        hs::paintDarkBackground (g, r, juce::Image());
        g.setColour (theme::paper.withAlpha (0.15f)); g.drawVerticalLine ((int) r.getX(), r.getY(), r.getBottom());
        auto a = r.reduced (16, 12);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("RUTA DE LA SEÑAL"), a.removeFromTop (16), juce::Justification::centredLeft);
        a.removeFromTop (6);
        // RUTA DE VUELO: la senal pasa por cuatro puntos, en el orden real.
        // Cada punto crece y se ilumina mientras actua.
        const auto& m = proc.meters;
        const bool compFirst = proc.iv (ids::order) == 1;
        struct Wp { juce::String name; float db; juce::Colour c; float scale; bool eq; };
        const Wp gate { T ("PUERTA"), m.gate.load(), kGate, 40, false }, comp { T ("COMPRESOR"), m.comp.load(), kComp, 20, false },
                 eq { T ("EQ LANCASTER"), 0.0f, theme::bandColour (3), 1, true }, ds { T ("DE-ESSER"), m.ds.load(), kDs, 12, false };
        const Wp wps[4] = { gate, compFirst ? comp : eq, compFirst ? eq : comp, ds };
        g.setColour (theme::paper.withAlpha (0.55f)); g.setFont (theme::font (9.0f, 700, 0.14f));
        g.drawText (T ("ENTRADA"), a.removeFromTop (14), juce::Justification::centredLeft);
        auto foot = a.removeFromBottom (14);
        g.drawText (T ("SALIDA"), foot, juce::Justification::centredLeft);
        const float colL = a.getX() + 26;
        juce::Point<float> pts[4];
        for (int i = 0; i < 4; ++i)
            pts[i] = { colL + ((i % 2 == 0) ? 0.0f : 22.0f), a.getY() + 20 + (a.getHeight() - 40) * i / 3.0f };
        // tramos de la ruta (magenta, como en las cartas) y el avion que la recorre
        juce::Path route; route.startNewSubPath (colL, a.getY() - 2); for (auto& p : pts) route.lineTo (p); route.lineTo (colL + 11, a.getBottom() + 2);
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.strokePath (route, juce::PathStrokeType (5.0f));
        g.setColour (juce::Colour (0xffd4537e)); g.strokePath (route, juce::PathStrokeType (2.2f));
        {
            const float len = route.getLength(), pos = std::fmod ((float) routeT * 60.0f, len);
            const auto p = route.getPointAlongPath (pos), q = route.getPointAlongPath (juce::jmin (len, pos + 2.0f));
            const float ang = std::atan2 (q.y - p.y, q.x - p.x);
            juce::Path pl;   // avion visto desde arriba
            pl.addRoundedRectangle (-9.0f, -1.6f, 18.0f, 3.2f, 1.5f);
            pl.addRoundedRectangle (-2.0f, -8.0f, 4.0f, 16.0f, 1.5f);
            pl.addRoundedRectangle (-9.0f, -4.0f, 2.5f, 8.0f, 1.0f);
            g.setColour (theme::paper); g.fillPath (pl, juce::AffineTransform::rotation (ang).translated (p));
        }
        for (int i = 0; i < 4; ++i)
        {
            const auto& w = wps[i];
            const float act = w.eq ? 0.45f : juce::jlimit (0.0f, 1.0f, w.db / w.scale);
            const float R = 9.0f + 9.0f * act;
            const auto c = w.c;
            if (act > 0.02f) { g.setColour (c.withAlpha (0.18f + 0.3f * act)); g.fillEllipse (juce::Rectangle<float> (R * 2.6f, R * 2.6f).withCentre (pts[i])); }
            // punto de paso: rombo con anillo (simbolo de carta)
            juce::Path d; d.addStar (pts[i], 4, R * 0.5f, R, 0.0f);
            g.setColour (juce::Colour (0xff0b1724)); g.fillEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (pts[i]));
            g.setColour (c.withAlpha (0.35f + 0.65f * juce::jmax (act, 0.25f))); g.fillPath (d);
            g.setColour (c); g.drawEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (pts[i]), 1.8f);
            // rotulo al lado
            const float lx = colL + 50;
            auto lab = juce::Rectangle<float> (lx, pts[i].y - 15, a.getRight() - lx, 30);
            g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (9.0f, 700, 0.12f));
            g.drawText (juce::String (i + 1) + "  " + w.name, lab.removeFromTop (14), juce::Justification::centredLeft);
            g.setColour (w.eq ? theme::paper.withAlpha (0.55f) : (act > 0.02f ? c : theme::paper.withAlpha (0.55f)));
            g.setFont (theme::font (12.0f, 700));
            g.drawText (w.eq ? T ("TONO") : (w.db < 0.05f ? juce::String ("0,0 dB") : "-" + heq::theme::num (w.db, 1) + " dB"), lab, juce::Justification::centredLeft);
        }
    }
private:
    double routeT = 0;
    void timerCallback() override { routeT += 1.0 / 30.0; repaint (getLocalBounds().withTrimmedLeft (getWidth() - 240)); }
    CanalProcessor& proc;
    vintage::CurveView curve;
    juce::Image plane;
};

// Panel inferior: la EQ Lancaster (la misma de Vuelo EQ) y debajo la dinamica
class DynPanel : public vintage::ModePanel
{
public:
    explicit DynPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        gThr = knob (ids::gateThr, T ("UMBRAL"), kGate, T ("Nivel por debajo del cual la puerta baja"));
        gRange = knob (ids::gateRange, T ("REDUCCIÓN"), kGate, T ("Cuánto baja. 0 dB: la puerta no hace nada"));
        gRel = knob (ids::gateRel, T ("CIERRE"), kGate, T ("Lo que tarda en cerrarse"));
        cThr = knob (ids::compThr, T ("UMBRAL"), kComp, T ("A partir de aquí comprime. 0 dB: no comprime"));
        cRatio = knob (ids::compRatio, "RATIO", kComp, T ("Cuánto comprime por encima del umbral"));
        cAtt = knob (ids::compAtt, T ("ATAQUE"), kComp, T ("Más lento deja pasar más pegada"));
        cRel = knob (ids::compRel, "RELEASE", kComp, T ("Lo que tarda en soltar"));
        cMake = knob (ids::compMakeup, T ("GANANCIA"), kComp, T ("Recupera el volumen que quita el compresor"));
        cStyle = combo (ids::compStyle, T ("ESTILO"), T ("El carácter del motor de Cabina: limpio, clásico, óptico, vocal, bus, punch o bombeo"));
        cStyle->box->setItems ({ "Limpio", T ("Clásico"), "Opto", "Vocal", "Bus", "Punch", "Bombeo" });
        dFreq = knob (ids::dsFreq, T ("FRECUENCIA"), kDs, T ("Desde dónde baja las eses"));
        dAmt = knob (ids::dsAmount, T ("CANTIDAD"), kDs, T ("Reducción máxima de las eses. 0 dB: apagado"));
        ord = combo (ids::order, T ("ORDEN"), T ("Compresor antes o después de la EQ"));
        ord->box->setItems ({ T ("EQ primero"), T ("Compresor primero") });
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("PUERTA"), kGate);
        ui::paintGroup (g, g2, T ("COMPRESOR"), kComp);
        ui::paintGroup (g, g3, T ("DE-ESSER"), kDs);
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.24f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.54f)); p.removeFromLeft (12); g3 = p;
        const int slot = 84;   // mismo tamano de mando en las tres secciones
        auto row = [&] (juce::Rectangle<int> r, std::initializer_list<Knob*> ks)
        {
            const int w = juce::jmin (slot, r.getWidth() / (int) ks.size());
            auto inner = r.withSizeKeepingCentre (w * (int) ks.size(), r.getHeight());
            for (auto* k : ks) place (inner.removeFromLeft (w), k);
        };
        row (g1.reduced (8, 12).withTrimmedTop (6), { gThr, gRange, gRel });
        { auto r = g2.reduced (8, 12).withTrimmedTop (6); auto side = r.removeFromRight (150);
          row (r, { cThr, cRatio, cAtt, cRel, cMake });
          place (side.removeFromTop (48), cStyle); side.removeFromTop (6); place (side.removeFromTop (48), ord); }
        row (g3.reduced (8, 12).withTrimmedTop (6), { dFreq, dAmt });
    }
private:
    Knob* gThr {}, * gRange {}, * gRel {}, * cThr {}, * cRatio {}, * cAtt {}, * cRel {}, * cMake {}, * dFreq {}, * dAmt {};
    Combo* cStyle {}, * ord {};
    juce::Rectangle<int> g1, g2, g3;
};

class CanalPanel : public juce::Component
{
public:
    explicit CanalPanel (juce::AudioProcessorValueTreeState& s) : eq (s), dyn (s) { addAndMakeVisible (eq); addAndMakeVisible (dyn); }
    void resized() override { auto r = getLocalBounds(); eq.setBounds (r.removeFromTop (juce::roundToInt (r.getHeight() * 0.6f))); dyn.setBounds (r); }
private:
    la::Panel eq;
    DynPanel dyn;
};

juce::AudioProcessorEditor* CanalProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "CANAL HANKINS CH", [] { return T ("Puerta · EQ Lancaster · compresor · de-esser"); },
        std::make_unique<CanalDisplay> (*this), std::make_unique<CanalPanel> (apvts), 1120, 800, 440);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CanalProcessor(); }
#endif
