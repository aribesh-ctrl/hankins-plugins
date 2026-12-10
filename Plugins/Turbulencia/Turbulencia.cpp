// ============================================================================
//  Damper Resonances, by Hankins Studio
//  Supresor de resonancias (referencias: oeksound soothe2, Sonible
//  smart:EQ en modo dinamico, TDR Nova):
//   - Analiza el espectro en tiempo real (FFT de 2048, 75 % de solape) y lo
//     compara con su propia forma suavizada: lo que sobresale (picos
//     estrechos, silbidos, "cajas", asperezas) se baja solo mientras sobresale.
//   - PROFUNDIDAD: cuanto puede bajar como maximo (0 = en blanco).
//   - SELECTIVIDAD: cuanto tiene que sobresalir algo para tocarlo.
//   - NITIDEZ: estrecho (resonancias puntuales) o ancho (zonas asperas).
//   - Rango de frecuencias, ataque/release y enlace estereo.
//   - Modos (referencia de manejo: Mercurial Tones Dagon): Suave, Duro,
//     Perceptual (pondera por como oimos: actua mas en 2-5 kHz), Volumen
//     (baja todo el rango cuando la energia da un salto) e Inteligente
//     (umbral automatico segun lo que sobresale en ese material).
//   - Cuatro nodos sobre la pantalla: mas o menos accion en cada zona.
//   - Estudio (FFT 2048, 43 ms) o Directo (FFT 512, 10,7 ms).
//   - Puntos calientes: las tres zonas que mas se han tocado en los
//     ultimos segundos, con frecuencia y nota; pulsando se escuchan solas.
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Spectral.h"
#include "Dynamics.h"
#include "VintageEQ.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String depth { "tz_depth" }, sel { "tz_sel" }, sharp { "tz_sharp" }, lo { "tz_lo" }, hi { "tz_hi" },
        rel { "tz_rel" }, mode { "tz_mode" }, link { "tz_link" }, tilt { "tz_tilt" }, att { "tz_att" };
    inline juce::String nodeF (int i) { return "tz_n" + juce::String (i + 1) + "_f"; }
    inline juce::String nodeG (int i) { return "tz_n" + juce::String (i + 1) + "_g"; }
    static constexpr int numNodes = 4;
    static constexpr float nodeDefaultHz[numNodes] { 200.0f, 800.0f, 3000.0f, 9000.0f };
}
static const juce::Colour kAccent = theme::bandColour (6);

static juce::String fmtHz (float v) { return v >= 1000 ? heq::theme::num (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

static juce::AudioProcessorValueTreeState::ParameterLayout turbLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return fmtHz (v); });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::depth, 1 }, T ("Profundidad"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::sel, 1 }, T ("Selectividad"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::sharp, 1 }, T ("Nitidez"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct));
    NormalisableRange<float> lr (20.0f, 4000.0f, 1.0f); lr.setSkewForCentre (250.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::lo, 1 }, T ("Desde"), lr, 150.0f, hz));
    NormalisableRange<float> hr (1000.0f, 20000.0f, 1.0f); hr.setSkewForCentre (6000.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::hi, 1 }, T ("Hasta"), hr, 16000.0f, hz));
    NormalisableRange<float> rr (10.0f, 500.0f, 0.1f); rr.setSkewForCentre (80.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::rel, 1 }, T ("Release"), rr, 80.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    // los dos primeros conservan su numero: las sesiones antiguas siguen igual
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Modo"), StringArray { "Suave", "Duro", "Perceptual", "Volumen", "Inteligente" }, 0));
    NormalisableRange<float> ar (0.5f, 50.0f, 0.01f); ar.setSkewForCentre (5.0f);
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::att, 1 }, T ("Ataque"), ar, 4.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, v < 10 ? 1 : 0) + " ms"; })));
    for (int i = 0; i < ids::numNodes; ++i)
    {
        NormalisableRange<float> nr (40.0f, 18000.0f, 1.0f); nr.setSkewForCentre (1000.0f);
        l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::nodeF (i), 1 }, T ("Nodo ") + String (i + 1) + T (": frecuencia"), nr, ids::nodeDefaultHz[i], hz));
        l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::nodeG (i), 1 }, T ("Nodo ") + String (i + 1) + T (": acción"), NormalisableRange<float> (-100, 100, 0.1f), 0.0f,
                 AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < -0.5f ? T ("Menos ") + String (roundToInt (-v)) + " %" : v > 0.5f ? T ("Más ") + String (roundToInt (v)) + " %" : T ("Neutro"); })));
    }
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::link, 1 }, T ("Enlace estéreo"), true));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::tilt, 1 }, T ("Inclinación"), NormalisableRange<float> (-100, 100, 0.1f), 0.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < -2 ? T ("Más en graves ") + String (roundToInt (-v)) : v > 2 ? T ("Más en agudos ") + String (roundToInt (v)) : T ("Neutra"); })));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> turbPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Supresor de resonancias (estilo soothe2): zonas y ataques segun los usos que publican
    // oeksound y los foros de mezcla: voz 1,5-12 kHz para asperezas y 4-16 kHz para sibilancia;
    // caja de guitarra acustica en 150-1200 Hz; platos por encima de 3 kHz; bajo en 40-400 Hz con
    // release largo; master con poca profundidad.
    return {
        P ("Instrumento/Voz", "Más suave (asperezas)",          { { depth, 45 }, { sel, 55 }, { sharp, 55 }, { lo, 1500 }, { hi, 12000 }, { rel, 80 } }),
        P ("Instrumento/Voz", "Nasal o de caja",                { { depth, 50 }, { sel, 50 }, { sharp, 40 }, { lo, 300 }, { hi, 3000 }, { rel, 120 } }),
        P ("Instrumento/Voz", "Sibilancia y silbidos",          { { depth, 55 }, { sel, 60 }, { sharp, 70 }, { lo, 4000 }, { hi, 16000 }, { rel, 40 }, { tilt, 40 } }),
        P ("Instrumento/Voz", "Gritada (rock)",                 { { depth, 60 }, { sel, 50 }, { sharp, 50 }, { lo, 1200 }, { hi, 8000 }, { rel, 60 }, { mode, 1 } }),
        P ("Instrumento/Coros", "Pared sin dureza",             { { depth, 45 }, { sel, 50 }, { sharp, 50 }, { lo, 2000 }, { hi, 10000 }, { rel, 80 } }),
        P ("Instrumento/Coros", "Sin barro",                    { { depth, 40 }, { sel, 50 }, { sharp, 40 }, { lo, 200 }, { hi, 1000 }, { rel, 150 } }),
        P ("Instrumento/Coros", "Sibilancia apilada",           { { depth, 55 }, { sel, 60 }, { sharp, 70 }, { lo, 4000 }, { hi, 14000 }, { rel, 40 } }),
        P ("Instrumento/Caja", "Sin pitido",                    { { depth, 55 }, { sel, 60 }, { sharp, 85 }, { lo, 300 }, { hi, 2500 }, { rel, 150 }, { mode, 1 } }),
        P ("Instrumento/Caja", "Bordonero menos áspero",        { { depth, 45 }, { sel, 50 }, { sharp, 50 }, { lo, 3000 }, { hi, 9000 }, { rel, 60 } }),
        P ("Instrumento/Caja", "Anillo de la caja",             { { depth, 60 }, { sel, 65 }, { sharp, 90 }, { lo, 400 }, { hi, 1200 }, { rel, 200 }, { mode, 1 } }),
        P ("Instrumento/Overheads", "Sin chirrido",             { { depth, 50 }, { sel, 50 }, { sharp, 50 }, { lo, 3000 }, { hi, 16000 }, { rel, 50 }, { tilt, 30 } }),
        P ("Instrumento/Overheads", "Platos suaves",            { { depth, 40 }, { sel, 45 }, { sharp, 45 }, { lo, 4000 }, { hi, 16000 }, { rel, 80 } }),
        P ("Instrumento/Overheads", "Sala sin resonancias",     { { depth, 40 }, { sel, 55 }, { sharp, 60 }, { lo, 150 }, { hi, 1500 }, { rel, 150 } }),
        P ("Instrumento/Bajo", "Notas que retumban",            { { depth, 45 }, { sel, 55 }, { sharp, 60 }, { lo, 40 }, { hi, 400 }, { rel, 200 }, { tilt, -40 } }),
        P ("Instrumento/Bajo", "Cuerdas menos ásperas",         { { depth, 35 }, { sel, 50 }, { sharp, 50 }, { lo, 800 }, { hi, 5000 }, { rel, 80 } }),
        P ("Instrumento/Bajo", "808 uniforme",                  { { depth, 50 }, { sel, 60 }, { sharp, 70 }, { lo, 30 }, { hi, 200 }, { rel, 250 }, { tilt, -50 } }),
        P ("Instrumento/Guitarra acústica", "Resonancias de la caja", { { depth, 45 }, { sel, 55 }, { sharp, 70 }, { lo, 150 }, { hi, 1200 }, { rel, 150 } }),
        P ("Instrumento/Guitarra acústica", "Púa menos dura",   { { depth, 40 }, { sel, 50 }, { sharp, 55 }, { lo, 2000 }, { hi, 10000 }, { rel, 60 } }),
        P ("Instrumento/Guitarra acústica", "Rasgueo suave",    { { depth, 35 }, { sel, 45 }, { sharp, 45 }, { lo, 200 }, { hi, 8000 }, { rel, 80 } }),
        P ("Instrumento/Guitarra eléctrica", "Distorsión menos áspera", { { depth, 50 }, { sel, 45 }, { sharp, 45 }, { lo, 2000 }, { hi, 9000 }, { rel, 70 } }),
        P ("Instrumento/Guitarra eléctrica", "Sin barro de pantalla", { { depth, 40 }, { sel, 50 }, { sharp, 50 }, { lo, 200 }, { hi, 1000 }, { rel, 120 } }),
        P ("Instrumento/Guitarra eléctrica", "Limpia sin silbido", { { depth, 40 }, { sel, 55 }, { sharp, 65 }, { lo, 3000 }, { hi, 12000 }, { rel, 50 } }),
        P ("Instrumento/Piano", "Notas que saltan",             { { depth, 35 }, { sel, 60 }, { sharp, 65 }, { lo, 100 }, { hi, 2000 }, { rel, 150 } }),
        P ("Instrumento/Piano", "Agudos menos metálicos",       { { depth, 35 }, { sel, 50 }, { sharp, 50 }, { lo, 2500 }, { hi, 10000 }, { rel, 70 } }),
        P ("Instrumento/Piano", "Vertical (caja)",              { { depth, 45 }, { sel, 50 }, { sharp, 45 }, { lo, 250 }, { hi, 1500 }, { rel, 120 } }),
        P ("Instrumento/Metales", "Menos chillones",            { { depth, 45 }, { sel, 50 }, { sharp, 50 }, { lo, 1500 }, { hi, 8000 }, { rel, 70 } }),
        P ("Instrumento/Metales", "Trompeta con sordina",       { { depth, 40 }, { sel, 55 }, { sharp, 60 }, { lo, 1000 }, { hi, 5000 }, { rel, 80 } }),
        P ("Instrumento/Metales", "Saxo sin graznido",          { { depth, 45 }, { sel, 50 }, { sharp, 55 }, { lo, 800 }, { hi, 4000 }, { rel, 90 } }),
        P ("Instrumento/Cuerdas", "Arco menos rasposo",         { { depth, 40 }, { sel, 50 }, { sharp, 50 }, { lo, 2000 }, { hi, 9000 }, { rel, 70 } }),
        P ("Instrumento/Cuerdas", "Violín agudo",               { { depth, 45 }, { sel, 55 }, { sharp, 55 }, { lo, 3000 }, { hi, 12000 }, { rel, 60 } }),
        P ("Instrumento/Cuerdas", "Resonancias de sala",        { { depth, 35 }, { sel, 55 }, { sharp, 60 }, { lo, 100 }, { hi, 1000 }, { rel, 180 } }),
        P ("Tarea/Mezcla y máster", "Máster: solo lo justo",   { { depth, 20 }, { sel, 65 }, { sharp, 55 }, { lo, 200 }, { hi, 16000 }, { rel, 100 } }),
        P ("Tarea/Mezcla y máster", "Bus de voces",            { { depth, 35 }, { sel, 55 }, { sharp, 50 }, { lo, 800 }, { hi, 12000 }, { rel, 80 } }),
        P ("Tarea/Mezcla y máster", "Bus de batería",          { { depth, 30 }, { sel, 50 }, { sharp, 50 }, { lo, 2000 }, { hi, 16000 }, { rel, 60 } }),
        P ("Tarea/Postproducción", "Diálogo con sala",         { { depth, 40 }, { sel, 50 }, { sharp, 45 }, { lo, 200 }, { hi, 6000 }, { rel, 120 } }),
        P ("Tarea/Postproducción", "Diálogo de exteriores",    { { depth, 50 }, { sel, 45 }, { sharp, 45 }, { lo, 1500 }, { hi, 10000 }, { rel, 70 } }),
        P ("Tarea/Limpieza", "A fondo (duro)",                 { { depth, 75 }, { sel, 40 }, { sharp, 50 }, { lo, 100 }, { hi, 18000 }, { rel, 60 }, { mode, 1 } }),
        P ("Tarea/Limpieza", "Inteligente (amplio)",           { { depth, 45 }, { sel, 50 }, { sharp, 50 }, { lo, 100 }, { hi, 16000 }, { rel, 80 }, { mode, 4 } }),
    };
}

// ============================================================================
class TurbulenciaProcessor : public hs::PluginBase
{
public:
    static constexpr int maxBins = 1025;
    TurbulenciaProcessor() : PluginBase (turbLayout(), "Turbulencia", turbPresets(), "Damper Resonances")
    {
        for (auto& x : dispIn) x = -120.0f;
        for (auto& x : dispRef) x = -120.0f;
        for (auto& x : dispGr) x = 0.0f;
        for (auto& x : dispHot) x = 0.0f;
        for (int i = 0; i < ids::numNodes; ++i)   // punteros fijos: en el hilo de audio no se crean textos ni se buscan nombres
        {
            nodeFp[(size_t) i] = apvts.getRawParameterValue (ids::nodeF (i));
            nodeGp[(size_t) i] = apvts.getRawParameterValue (ids::nodeG (i));
        }
    }

    // Estudio (0): FFT 2048, 43 ms. Directo (1): FFT 512, 10,7 ms. Cambio con fundido (como los modos).
    bool supportsLive() const override { return true; }
    int quality() const { return output.structure (0); }
    void requestStructure() override { output.requestStructure ({ bv (hs::cid::live) ? 1 : 0 }); }
    int currentLatency() const override { return quality() == 1 ? 512 : 2048; }

    void prepare (double, int, int nCh) override
    {
        stft[0].prepare (11, nCh, [this] (std::complex<float>** b, int c, int n) { frame (b, c, n); });
        stft[1].prepare (9, nCh, [this] (std::complex<float>** b, int c, int n) { frame (b, c, n); });
        activeQ = quality();
        resetState();
    }
    void resetState() override
    {
        for (auto& st : stft) st.reset();
        for (auto& c : grState) c.fill (0.0f);
        for (auto& c : longTerm) c.fill (-120.0f);
        bandSlow.fill (-120.0f); volGr.fill (0.0f);
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int q = quality();
        if (q != activeQ) { stft[(size_t) q].reset(); for (auto& c : grState) c.fill (0.0f); activeQ = q; }
        stft[(size_t) q].process (buffer.getArrayOfWritePointers(), nCh, buffer.getNumSamples());
    }

    std::array<std::atomic<float>, maxBins> dispIn {}, dispRef {}, dispGr {}, dispHot {};
    std::atomic<int> dispBins { 1025 };
    std::atomic<float> auditionHz { 0.0f };   // >0: se escucha solo esa zona (puntos calientes)
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Damper Resonances"; }

    // Peso de los cuatro nodos en una frecuencia: 1 = neutro, 0 = nada, 2 = el doble
    float nodeWeight (float f) const
    {
        float w = 0.0f;
        for (int i = 0; i < ids::numNodes; ++i)
        {
            const float g = nodeGp[(size_t) i]->load() / 100.0f;
            if (std::abs (g) < 0.005f) continue;
            const float o = std::log2 (f / juce::jmax (1.0f, nodeFp[(size_t) i]->load())) / 0.55f;   // campana de ~1 octava
            w += g * std::exp (-0.5f * o * o);
        }
        return juce::jlimit (0.0f, 2.0f, 1.0f + w);
    }

    // Ponderacion de como oimos (curva A, normalizada a 1 kHz y acotada): mas accion donde el oido es mas sensible
    static float perceptualDb (float f)
    {
        const double f2 = (double) f * f;
        const double ra = (12194.0 * 12194.0 * f2 * f2) / ((f2 + 20.6 * 20.6) * std::sqrt ((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
        return juce::jlimit (-12.0f, 3.0f, (float) (20.0 * std::log10 (ra + 1e-12) + 2.0));
    }

private:
    void frame (std::complex<float>** bins, int nCh, int numBins)
    {
        const int mode = juce::jlimit (0, 4, iv (ids::mode));
        const float depthMax = 18.0f * v (ids::depth) / 100.0f;
        const double binHz = fs / ((numBins - 1) * 2.0);
        float selDb = 12.0f - 10.0f * v (ids::sel) / 100.0f;                   // 12 dB (poco selectivo) .. 2 dB (muy)
        float widthOct = 1.0f - 0.85f * v (ids::sharp) / 100.0f;                // foco: 1 octava (ancho) .. 0,15 (quirurgico)
        if (mode == 2) widthOct = std::min (1.2f, widthOct * 1.4f);             // perceptual: referencia mas ancha, mas suave
        const bool hard = mode == 1, link = bv (ids::link);
        const float lo = v (ids::lo), hi = std::max (v (ids::lo) * 1.2f, v (ids::hi));
        const float tilt = v (ids::tilt) / 100.0f;
        const float hop = (float) ((numBins - 1) * 2 / 4);
        const float relC = std::exp (-hop / (0.001f * v (ids::rel) * (float) fs)), attC = std::exp (-hop / (0.001f * v (ids::att) * (float) fs));
        const float ltC = std::exp (-hop / (2.0f * (float) fs));                // media larga del tema (~2 s)
        const float norm = 1.0f / (float) ((numBins - 1) * 2);
        const float aud = auditionHz.load();
        dispBins = numBins;

        // autocuracion: si algo del estado deja de ser un numero, se reinicia en lugar de arrastrarlo
        for (int c = 0; c < nCh; ++c)
            for (int k = 0; k < numBins; ++k)
                if (! std::isfinite (bins[c][k].real()) || ! std::isfinite (bins[c][k].imag())) { bins[c][k] = {}; needHeal = true; }
        for (auto& st : grState) for (auto& x : st) if (! std::isfinite (x)) { x = 0.0f; needHeal = true; }
        for (auto& x : volGr) if (! std::isfinite (x)) x = 0.0f;
        for (auto& x : bandSlow) if (! std::isfinite (x)) x = -120.0f;

        std::array<std::array<float, maxBins>, 2> db;
        for (int c = 0; c < nCh; ++c)
            for (int k = 0; k < numBins; ++k)
                db[(size_t) c][(size_t) k] = 10.0f * std::log10 (std::norm (bins[c][k]) * norm * norm * 4.0f + 1e-14f);
        if (link && nCh > 1) for (int k = 0; k < numBins; ++k) db[0][(size_t) k] = db[1][(size_t) k] = std::max (db[0][(size_t) k], db[1][(size_t) k]);

        const int chans = (link || nCh == 1) ? 1 : nCh;
        for (int c = 0; c < chans; ++c)
        {
            auto& d = db[(size_t) c];
            std::array<double, maxBins + 1> cum {};
            for (int k = 0; k < numBins; ++k) cum[(size_t) k + 1] = cum[(size_t) k] + d[(size_t) k];
            std::array<float, maxBins> ref {}, gr {}, weight {};
            const float half = std::pow (2.0f, widthOct * 0.5f);
            for (int k = 1; k < numBins; ++k)
            {
                const int a = juce::jlimit (1, numBins - 1, (int) (k / half)), b = juce::jlimit (a + 1, numBins, (int) (k * half) + 1);
                ref[(size_t) k] = (float) ((cum[(size_t) b] - cum[(size_t) a]) / (b - a));
            }
            // peso por bin: rango, inclinacion, nodos y (en Perceptual) el oido
            for (int k = 1; k < numBins; ++k)
            {
                const float f = (float) (k * binHz);
                const float inR = juce::jlimit (0.0f, 1.0f, std::min ((f - lo * 0.8f) / (lo * 0.2f), (hi * 1.2f - f) / (hi * 0.2f)));
                const float tw = juce::jlimit (0.0f, 2.0f, 1.0f + tilt * juce::jlimit (-1.0f, 1.0f, std::log2 (f / 1000.0f) / 4.0f));
                float w = inR * tw * nodeWeight (f);
                if (mode == 2) w *= juce::jlimit (0.3f, 1.5f, 1.0f + perceptualDb (f) / 12.0f);
                weight[(size_t) k] = w;
            }

            if (mode == 4)
            {
                // Inteligente: el umbral sale del propio material. Media y dispersion de lo que sobresale en el rango;
                // solo se toca lo que se sale de lo habitual en esa mezcla (SELECTIVIDAD lo hace mas o menos exigente).
                double sum = 0, sum2 = 0; int n = 0;
                for (int k = 1; k < numBins; ++k)
                    if (weight[(size_t) k] > 0.5f && d[(size_t) k] > -90.0f)
                    { const double e = d[(size_t) k] - ref[(size_t) k]; sum += e; sum2 += e * e; ++n; }
                const double mean = n > 0 ? sum / n : 0.0, sd = n > 1 ? std::sqrt (std::max (0.0, sum2 / n - mean * mean)) : 3.0;
                selDb = (float) juce::jlimit (1.5, 14.0, mean + (0.6 + 1.6 * (1.0 - v (ids::sel) / 100.0)) * sd);
            }

            float bandE = -120.0f;
            if (mode == 3)
            {
                // Volumen: energia del rango frente a su media lenta; si da un salto, se baja todo el rango a la vez
                double e = 0; for (int k = 1; k < numBins; ++k) e += weight[(size_t) k] > 0.5f ? std::pow (10.0, d[(size_t) k] / 10.0) : 0.0;
                bandE = (float) (10.0 * std::log10 (e + 1e-14));
                float& slow = bandSlow[(size_t) c];
                if (slow < -110.0f) slow = bandE;
                const float jump = bandE - slow - selDb;
                const float tgt = jump > 0.0f ? depthMax * (1.0f - std::exp (-jump / 6.0f)) : 0.0f;
                float& vg = volGr[(size_t) c];
                vg = tgt > vg ? attC * vg + (1 - attC) * tgt : relC * vg + (1 - relC) * tgt;
                slow = 0.995f * slow + 0.005f * bandE;   // media de ~1 s: los golpes no la arrastran
            }

            for (int k = 1; k < numBins; ++k)
            {
                float target = 0.0f;
                if (mode == 3) target = volGr[(size_t) c];
                else
                {
                    const float excess = d[(size_t) k] - ref[(size_t) k] - selDb;
                    if (excess > 0.0f)
                        target = hard ? std::min (depthMax, excess) : depthMax * (1.0f - std::exp (-excess / 6.0f));
                }
                target *= weight[(size_t) k];
                if (d[(size_t) k] < -90.0f) target = 0.0f;   // nada que suavizar en el silencio
                float& s = grState[(size_t) c][(size_t) k];
                s = target > s ? attC * s + (1 - attC) * target : relC * s + (1 - relC) * target;
                gr[(size_t) k] = s;
                float& lt = longTerm[(size_t) c][(size_t) k];
                lt = ltC * lt + (1 - ltC) * d[(size_t) k];
            }
            for (int k = 2; k < numBins - 1; ++k) gr[(size_t) k] = 0.25f * gr[(size_t) k - 1] + 0.5f * gr[(size_t) k] + 0.25f * gr[(size_t) k + 1];
            for (int cc = (chans == 1 ? 0 : c); cc < (chans == 1 ? nCh : c + 1); ++cc)
                for (int k = 1; k < numBins; ++k)
                {
                    float gmul = gr[(size_t) k] > 0.001f ? (float) dyn::dbToGain (-gr[(size_t) k]) : 1.0f;
                    if (aud > 0.0f)
                    {
                        // escucha de un punto caliente: solo un tercio de octava alrededor (bordes suaves)
                        const float o = std::abs (std::log2 ((float) (k * binHz) / aud)) * 3.0f;
                        gmul *= o < 0.5f ? 1.0f : std::exp (-6.0f * (o - 0.5f));
                    }
                    if (gmul != 1.0f) bins[cc][k] *= gmul;
                }
                if (aud > 0.0f) for (int cc = 0; cc < nCh; ++cc) bins[cc][0] = 0.0f;
            if (c == 0)
            {
                const float hotDecay = std::exp (-hop / (10.0f * (float) fs));   // puntos calientes: lo de los ultimos ~10 s
                for (int k = 0; k < numBins; ++k)
                {
                    auto fin = [] (float v, float dflt) { return std::isfinite (v) ? v : dflt; };   // la pantalla nunca recibe NaN
                    dispIn[(size_t) k] = fin (d[(size_t) k], -140.0f); dispRef[(size_t) k] = fin (ref[(size_t) k] + selDb, -140.0f); dispGr[(size_t) k] = fin (gr[(size_t) k], 0.0f);
                    dispHot[(size_t) k] = fin (dispHot[(size_t) k].load (std::memory_order_relaxed) * hotDecay + gr[(size_t) k] * (1.0f - hotDecay), 0.0f);
                }
            }
        }
    }

    std::array<std::atomic<float>*, ids::numNodes> nodeFp {}, nodeGp {};
    std::array<spec::Stft, 2> stft;
    int activeQ = 0;
    std::array<std::array<float, maxBins>, 2> grState {}, longTerm {};
    std::array<float, 2> bandSlow {}, volGr {};
    bool needHeal = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TurbulenciaProcessor)
};

// ============================================================================
class TurbDisplay : public juce::Component, private juce::Timer
{
public:
    explicit TurbDisplay (TurbulenciaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~TurbDisplay() override { stopTimer(); proc.auditionHz = 0.0f; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        static const char* modeNames[] { "SUAVE", "DURO", "PERCEPTUAL", "VOLUMEN", "INTELIGENTE" };
        g.drawText (T ("ESPECTRO · LO QUE SOBRESALE SE SUAVIZA  ·  ") + T (modeNames[juce::jlimit (0, 4, proc.iv (ids::mode))])
                    + (proc.quality() == 1 ? T ("  ·  DIRECTO") : juce::String()), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (40); g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (theme::bandColour (0)); g.drawText (T ("■ REDUCCIÓN"), lg.removeFromRight (100), juce::Justification::centredRight);
            g.setColour (kAccent); g.drawText (T ("— UMBRAL"), lg.removeFromRight (80), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.7f)); g.drawText (T ("— ESPECTRO"), lg.removeFromRight (90), juce::Justification::centredRight);
            g.setColour (theme::bandColour (2)); g.drawText (T ("◆ NODOS"), lg.removeFromRight (80), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        // Amortiguador del tren a la izquierda: se comprime cuanto mas suaviza
        auto strut = a.removeFromLeft (juce::jmin (a.getHeight() * 0.42f, a.getWidth() * 0.15f));
        a.removeFromLeft (14);
        paintStrut (g, strut);
        plot = a.withTrimmedRight (36).withTrimmedBottom (14);
        top = plot.withTrimmedBottom (plot.getHeight() * 0.3f); bot = plot.withTrimmedTop (plot.getHeight() * 0.72f);
        const double fs = proc.fs;
        const int nb = juce::jmax (2, proc.dispBins.load());
        auto y = [&] (float db) { return top.getY() + juce::jlimit (0.0f, 1.0f, (-6.0f - db) / 96.0f) * top.getHeight(); };
        auto yg = [&] (float gr) { return bot.getY() + juce::jlimit (0.0f, 1.0f, gr / 18.0f) * bot.getHeight(); };
        auto binOf = [&] (double f) { return juce::jlimit (1, nb - 1, (int) (f * (nb - 1) * 2.0 / fs)); };
        g.setFont (theme::font (9.5f, 600));
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawVerticalLine ((int) x (f), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x (f) - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        for (float gr : { 0.0f, 6.0f, 12.0f, 18.0f })
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) yg (gr), bot.getX(), bot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawText (gr == 0 ? juce::String ("0") : "-" + juce::String ((int) gr), juce::Rectangle<float> (bot.getRight() + 4, yg (gr) - 6, 34, 12), juce::Justification::centredLeft);
        }
        const float lo = proc.v (ids::lo), hi = proc.v (ids::hi);
        g.setColour (kAccent.withAlpha (0.06f)); g.fillRect (juce::Rectangle<float> (x (lo), plot.getY(), x (hi) - x (lo), plot.getHeight()));
        auto curve = [&] (const std::array<std::atomic<float>, TurbulenciaProcessor::maxBins>& arr, bool isGr)
        {
            juce::Path p; bool started = false;
            for (float px = plot.getX(); px <= plot.getRight(); px += 2.0f)
            {
                const double f = fOf (px);
                const float v = arr[(size_t) binOf (f)].load();
                const float py = isGr ? yg (v) : y (v + 3.0f * (float) std::log2 (f / 1000.0));
                if (! started) { p.startNewSubPath (px, py); started = true; } else p.lineTo (px, py);
            }
            return p;
        };
        g.setColour (theme::paper.withAlpha (0.6f)); g.strokePath (curve (proc.dispIn, false), juce::PathStrokeType (1.0f));
        g.setColour (kAccent); g.strokePath (curve (proc.dispRef, false), juce::PathStrokeType (1.4f));
        auto grp = curve (proc.dispGr, true);
        juce::Path fill (grp); fill.lineTo (plot.getRight(), bot.getY()); fill.lineTo (plot.getX(), bot.getY()); fill.closeSubPath();
        g.setColour (theme::bandColour (0).withAlpha (0.45f)); g.fillPath (fill);
        g.setColour (theme::bandColour (0)); g.strokePath (grp, juce::PathStrokeType (1.4f));

        paintNodes (g);
        paintHotSpots (g, nb, fs);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hitNode (e.position);
        if (h != hoverNode) { hoverNode = h; repaint(); }
        setMouseCursor (h >= 0 || hitHot (e.position) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragNode = hitNode (e.position);
        if (dragNode >= 0)
        {
            for (auto* p : { param (ids::nodeF (dragNode)), param (ids::nodeG (dragNode)) }) p->beginChangeGesture();
            return;
        }
        const int h = hitHot (e.position);
        if (h >= 0) { proc.auditionHz = hotHz[(size_t) h]; auditioning = h; repaint(); }   // mantener pulsado: se escucha solo esa zona
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragNode < 0) return;
        set (ids::nodeF (dragNode), (float) juce::jlimit (40.0, 18000.0, fOf (e.position.x)));
        set (ids::nodeG (dragNode), juce::jlimit (-100.0f, 100.0f, (top.getCentreY() - e.position.y) / (top.getHeight() * 0.42f) * 100.0f));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragNode >= 0) for (auto* p : { param (ids::nodeF (dragNode)), param (ids::nodeG (dragNode)) }) p->endChangeGesture();
        dragNode = -1;
        if (auditioning >= 0) { proc.auditionHz = 0.0f; auditioning = -1; repaint(); }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int n = hitNode (e.position);
        if (n >= 0) { setGesture (ids::nodeG (n), 0.0f); return; }   // doble clic en un nodo: vuelve a neutro
        const int h = hitHot (e.position);
        if (h >= 0)
        {
            // doble clic en un punto caliente: el nodo neutro mas cercano se coloca ahi con mas accion
            int best = 0; float bd = 1e9f;
            for (int i = 0; i < ids::numNodes; ++i)
            {
                const float dd = std::abs (std::log2 (proc.v (ids::nodeF (i)) / hotHz[(size_t) h])) + (std::abs (proc.v (ids::nodeG (i))) > 1.0f ? 10.0f : 0.0f);
                if (dd < bd) { bd = dd; best = i; }
            }
            setGesture (ids::nodeF (best), hotHz[(size_t) h]);
            setGesture (ids::nodeG (best), 50.0f);
        }
    }

private:
    float x (double f) const { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
    double fOf (float px) const { return 20.0 * std::pow (1000.0, (px - plot.getX()) / plot.getWidth()); }
    juce::Point<float> nodePos (int i) const
    {
        return { x (proc.v (ids::nodeF (i))), top.getCentreY() - proc.v (ids::nodeG (i)) / 100.0f * top.getHeight() * 0.42f };
    }
    int hitNode (juce::Point<float> pt) const
    {
        for (int i = ids::numNodes - 1; i >= 0; --i) if (pt.getDistanceFrom (nodePos (i)) < 11.0f) return i;
        return -1;
    }
    int hitHot (juce::Point<float> pt) const
    {
        for (int i = 0; i < 3; ++i) if (hotRect[(size_t) i].contains (pt)) return i;
        return -1;
    }
    juce::RangedAudioParameter* param (const juce::String& id) const { return proc.apvts.getParameter (id); }
    void set (const juce::String& id, float v) { auto* p = param (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }
    void setGesture (const juce::String& id, float v) { auto* p = param (id); p->beginChangeGesture(); set (id, v); p->endChangeGesture(); }

    // Nodos: curva de accion (neutro en el centro de la pantalla de arriba) y cuatro rombos numerados
    void paintNodes (juce::Graphics& g)
    {
        const auto col = theme::bandColour (2);
        bool any = false;
        for (int i = 0; i < ids::numNodes; ++i) any |= std::abs (proc.v (ids::nodeG (i))) > 0.5f;
        juce::Path p;
        for (float px = plot.getX(); px <= plot.getRight(); px += 3.0f)
        {
            const float w = proc.nodeWeight ((float) fOf (px)) - 1.0f;
            const float py = top.getCentreY() - w * top.getHeight() * 0.42f;
            if (px == plot.getX()) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        const float dash[] { 4.0f, 4.0f }; juce::Path d; juce::PathStrokeType (any ? 1.6f : 1.0f).createDashedStroke (d, p, dash, 2);
        g.setColour (col.withAlpha (any ? 0.9f : 0.35f)); g.fillPath (d);
        for (int i = 0; i < ids::numNodes; ++i)
        {
            const auto c = nodePos (i);
            const bool hot = i == hoverNode || i == dragNode;
            juce::Path dia; const float s = hot ? 9.0f : 7.5f;
            dia.startNewSubPath (c.x, c.y - s); dia.lineTo (c.x + s, c.y); dia.lineTo (c.x, c.y + s); dia.lineTo (c.x - s, c.y); dia.closeSubPath();
            g.setColour (std::abs (proc.v (ids::nodeG (i))) > 0.5f ? col : col.withAlpha (0.45f)); g.fillPath (dia);
            g.setColour (theme::navyDeep); g.setFont (theme::font (9.0f, 700));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (16, 16).withCentre (c), juce::Justification::centred);
            if (hot)
            {
                const auto* pf = param (ids::nodeF (i)); const auto* pg = param (ids::nodeG (i));
                const auto txt = pf->getCurrentValueAsText() + "  ·  " + pg->getCurrentValueAsText();
                g.setFont (theme::font (10.0f, 700, 0.04f));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 16.0f;
                auto box = juce::Rectangle<float> (w, 20).withCentre (c.translated (0, -22)).constrainedWithin (top);
                g.setColour (theme::paper); g.fillRoundedRectangle (box, 10.0f);
                g.setColour (theme::navy); g.drawText (txt, box, juce::Justification::centred);
            }
        }
    }

    // Puntos calientes: las tres zonas que mas se han suavizado en los ultimos ~10 s
    void paintHotSpots (juce::Graphics& g, int nb, double fs)
    {
        std::vector<std::pair<float, float>> peaks;   // (dB acumulados, Hz)
        for (int k = 2; k < nb - 2; ++k)
        {
            const float v0 = proc.dispHot[(size_t) k].load();
            if (v0 < 0.15f) continue;   // algo de accion sostenida (no un instante)
            if (v0 >= proc.dispHot[(size_t) k - 1].load() && v0 >= proc.dispHot[(size_t) k + 1].load())
                peaks.push_back ({ v0, (float) (k * fs / ((nb - 1) * 2.0)) });
        }
        std::sort (peaks.begin(), peaks.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        std::vector<std::pair<float, float>> chosen;
        for (auto& pk : peaks)
        {
            bool near = false;
            for (auto& c : chosen) near |= std::abs (std::log2 (pk.second / c.second)) < 0.5f;   // media octava entre puntos
            if (! near) chosen.push_back (pk);
            if (chosen.size() == 3) break;
        }
        for (auto& rr : hotRect) rr = {};
        static const char* names[] { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
        g.setFont (theme::font (9.5f, 700, 0.04f));
        for (size_t i = 0; i < chosen.size(); ++i)
        {
            const float f = chosen[i].second;
            hotHz[i] = f;
            const int midi = (int) std::round (69.0 + 12.0 * std::log2 (f / 440.0));
            const juce::String txt = (f >= 1000 ? heq::theme::num (f / 1000.0, 2) + " kHz" : heq::theme::num (f, 0) + " Hz")
                                     + "  " + juce::String::fromUTF8 (names[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 26.0f;
            auto box = juce::Rectangle<float> (w, 18).withCentre ({ x (f), bot.getY() - 12.0f }).constrainedWithin (plot);
            for (size_t j = 0; j < i; ++j)   // que no se pisen: el siguiente baja una fila
                if (hotRect[j].expanded (3.0f).intersects (box)) box = box.withY (hotRect[j].getBottom() + 4.0f);
            hotRect[i] = box;
            const bool on = auditioning == (int) i;
            g.setColour (on ? theme::bandColour (0) : theme::navyDeep.withAlpha (0.85f)); g.fillRoundedRectangle (box, 9.0f);
            g.setColour (theme::bandColour (0)); g.drawRoundedRectangle (box, 9.0f, 1.2f);
            g.setColour (on ? theme::white : theme::paper);
            g.drawText (juce::String (i + 1) + "  " + txt, box, juce::Justification::centred);
            g.setColour (theme::bandColour (0).withAlpha (0.6f));
            g.drawVerticalLine ((int) x (f), box.getBottom(), bot.getBottom());
        }
        if (! chosen.empty())
        {
            g.setColour (theme::paper.withAlpha (0.55f)); g.setFont (theme::font (9.0f, 700, 0.1f));
            g.drawText (T ("PUNTOS CALIENTES: MANTÉN PULSADO PARA ESCUCHARLO SOLO · DOBLE CLIC PARA PONER UN NODO"),
                        bot.reduced (6, 2).removeFromBottom (14), juce::Justification::centredLeft);
        }
    }

    // ------------------------------------------------------------------
    //  Amortiguador oleoneumatico del tren: el cilindro baja sobre el
    //  vastago cromado y el compas (las dos bielas) se pliega. 12 dB o mas:
    //  carrera completa. Muelle con rebote, como un tren al tocar pista.
    // ------------------------------------------------------------------
    void paintStrut (juce::Graphics& g, juce::Rectangle<float> a)
    {
        using juce::Colour;
        auto readout = a.removeFromBottom (36);
        const float comp = juce::jlimit (-0.08f, 1.08f, strutPos);
        const float cx = a.getCentreX();
        const float ground = a.getBottom() - 4.0f;
        const float wheelR = juce::jmin (a.getWidth() * 0.24f, a.getHeight() * 0.09f);
        const float axleY = ground - wheelR;
        const float travel = a.getHeight() * 0.20f;
        const float cylH = a.getHeight() * 0.38f, cylW = juce::jmax (12.0f, a.getWidth() * 0.22f), rodW = cylW * 0.55f;
        const float cylBottom = axleY - wheelR * 0.4f - travel * (1.0f - comp) - 8.0f;   // extendido: vastago largo
        const float cylTop = cylBottom - cylH;
        // ala / fuselaje que sostiene el tren
        g.setColour (theme::paper.withAlpha (0.25f));
        g.fillRoundedRectangle (juce::Rectangle<float> (a.getX() + 2, cylTop - 10.0f, a.getWidth() - 4, 8.0f), 3.0f);
        // suelo
        g.setColour (theme::paper.withAlpha (0.35f)); g.drawLine (a.getX(), ground, a.getRight(), ground, 1.5f);
        // vastago cromado (de la rueda al cilindro)
        auto rod = juce::Rectangle<float> (cx - rodW * 0.5f, cylBottom - 6.0f, rodW, axleY - cylBottom + 6.0f);
        g.setGradientFill (juce::ColourGradient (Colour (0xffeef2f6), rod.getX(), 0, Colour (0xff8a97a8), rod.getRight(), 0, false));
        g.fillRect (rod);
        // cilindro (gris de tren de aterrizaje) con su collar
        auto cyl = juce::Rectangle<float> (cx - cylW * 0.5f, cylTop, cylW, cylH);
        g.setGradientFill (juce::ColourGradient (Colour (0xffb7c0cb), cyl.getX(), 0, Colour (0xff5d6876), cyl.getRight(), 0, false));
        g.fillRoundedRectangle (cyl, 3.0f);
        g.setColour (Colour (0xff3e4752)); g.fillRect (cyl.withTop (cyl.getBottom() - 6.0f).expanded (2.0f, 0));
        // compas (bielas): del cilindro al eje, con la rodilla hacia delante; se pliega al comprimir
        {
            const juce::Point<float> pTop (cx + cylW * 0.5f, cylBottom - 14.0f), pBot (cx + rodW * 0.5f, axleY - wheelR * 0.6f);
            const float len = (pBot.y - pTop.y) * 0.5f;
            const float link = (travel + 22.0f - 0.2f * wheelR) * 0.5f * 1.05f;   // longitud fija de cada biela (casi recta con el tren extendido)
            const float out = std::sqrt (std::max (0.0f, link * link - len * len));
            const juce::Point<float> knee (pTop.x + out + 2.0f, (pTop.y + pBot.y) * 0.5f);
            g.setColour (Colour (0xff8a97a8));
            g.drawLine ({ pTop, knee }, 3.0f); g.drawLine ({ knee, pBot }, 3.0f);
            g.setColour (Colour (0xff3e4752)); for (auto pt : { pTop, knee, pBot }) g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (pt));
        }
        // rueda
        g.setColour (Colour (0xff15191e)); g.fillEllipse (juce::Rectangle<float> (wheelR * 2, wheelR * 2).withCentre ({ cx, axleY }));
        g.setColour (Colour (0xffc9d3e2)); g.fillEllipse (juce::Rectangle<float> (wheelR * 0.9f, wheelR * 0.9f).withCentre ({ cx, axleY }));
        g.setColour (Colour (0xff3e4752)); g.fillEllipse (juce::Rectangle<float> (wheelR * 0.3f, wheelR * 0.3f).withCentre ({ cx, axleY }));
        // escala de carrera junto al cilindro
        g.setFont (theme::font (8.0f, 700));
        for (int k = 0; k <= 2; ++k)
        {
            const float yy = axleY - wheelR * 0.4f - travel * (1.0f - k / 2.0f) - 8.0f;
            g.setColour (theme::paper.withAlpha (0.45f)); g.drawLine (a.getX() + 2, yy, a.getX() + 8, yy, 1.0f);
            g.drawText (juce::String (k * 6), juce::Rectangle<float> (a.getX() + 9, yy - 6, 16, 12), juce::Justification::centredLeft);
        }
        g.setColour (theme::bandColour (0)); g.drawLine (a.getX() + 2, cylBottom, a.getX() + 12, cylBottom, 2.0f);
        // lectura exacta
        g.setColour (theme::bandColour (0));
        g.setFont (theme::font (16.0f, 700, 0.04f));
        g.drawText ((held > 0.05f ? "-" : "") + heq::theme::num (held, 1) + " dB", readout.removeFromTop (20), juce::Justification::centred);
        g.setColour (theme::paper.withAlpha (0.6f)); g.setFont (theme::font (8.5f, 700, 0.16f));
        g.drawText (T ("AMORTIGUA"), readout, juce::Justification::centredTop);
    }

    void timerCallback() override
    {
        // lo que mas se esta suavizando ahora mismo (en el rango), con un poco de memoria
        const int nb = juce::jmax (2, proc.dispBins.load());
        float mx = 0.0f;
        for (int k = 1; k < nb; ++k) mx = std::max (mx, proc.dispGr[(size_t) k].load (std::memory_order_relaxed));
        if (! std::isfinite (mx)) mx = 0.0f;
        held = mx > held ? mx : held * 0.92f + mx * 0.08f;
        if (! std::isfinite (held) || ! std::isfinite (strutPos) || ! std::isfinite (strutVel)) held = strutPos = strutVel = 0.0f;
        const float target = juce::jlimit (0.0f, 1.0f, held / 12.0f);
        const float dt = 1.0f / 30.0f;
        const float k = target > strutPos ? 260.0f : 90.0f, damping = target > strutPos ? 14.0f : 7.0f;   // toque rapido, rebote al soltar
        strutVel += (k * (target - strutPos) - damping * strutVel) * dt;
        strutPos = juce::jlimit (-0.1f, 1.1f, strutPos + strutVel * dt);
        repaint();
    }
    float held = 0.0f, strutPos = 0.0f, strutVel = 0.0f;
    TurbulenciaProcessor& proc;
    juce::Image plane;
    juce::Rectangle<float> plot, top, bot;
    int hoverNode = -1, dragNode = -1, auditioning = -1;
    std::array<float, 3> hotHz {};
    std::array<juce::Rectangle<float>, 3> hotRect {};
};

class TurbPanel : public vintage::ModePanel
{
public:
    explicit TurbPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        dep = knob (ids::depth, T ("PROFUNDIDAD"), kAccent, T ("Cuánto puede bajar como máximo lo que sobresale. A 0 no hace nada"));
        sel = knob (ids::sel, T ("SELECTIVIDAD"), kAccent, T ("Más alta: solo toca lo que sobresale mucho. Más baja: suaviza más cosas. En Inteligente, lo exigente que es el umbral automático"));
        shp = knob (ids::sharp, T ("FOCO"), kAccent, T ("Bajo: ancho y suave, zonas ásperas. Alto: estrecho y quirúrgico, resonancias puntuales"));
        lo = knob (ids::lo, T ("DESDE"), theme::bandColour (4), T ("Frecuencia más baja que se toca"));
        hi = knob (ids::hi, T ("HASTA"), theme::bandColour (4), T ("Frecuencia más alta que se toca"));
        tlt = knob (ids::tilt, T ("INCLINACIÓN"), theme::bandColour (4), T ("Reparte la acción: más en graves o más en agudos. Para zonas concretas, usa los nodos de la pantalla"));
        att = knob (ids::att, T ("ATAQUE"), theme::bandColour (2), T ("Lo rápido que actúa: corto atrapa los picos, largo deja pasar el ataque de las notas"));
        rel = knob (ids::rel, T ("RELEASE"), theme::bandColour (2), T ("Lo que tarda en soltar: corto es más transparente, largo más estable"));
        mod = combo (ids::mode, T ("MODO"), T ("Suave: progresivo y natural. Duro: baja todo lo que sobresale. Perceptual: más acción donde el oído es más sensible (2-5 kHz). Volumen: baja todo el rango cuando la energía da un salto. Inteligente: el umbral sale del propio material"));
        mod->box->setItems ({ "Suave", "Duro", "Perceptual", "Volumen", "Inteligente" });
        lnk = toggle (ids::link, T ("ENLACE ESTÉREO"), theme::bandColour (2), T ("Los dos canales se tratan igual: la imagen no se mueve"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("ACCIÓN"), kAccent);
        ui::paintGroup (g, g2, T ("RANGO"), theme::bandColour (4));
        ui::paintGroup (g, g3, T ("RESPUESTA"), theme::bandColour (2));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.32f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.32f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 3; place (r.removeFromLeft (w), dep); place (r.removeFromLeft (w), sel); place (r, shp); }
        { auto r = g2.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 3; place (r.removeFromLeft (w), lo); place (r.removeFromLeft (w), hi); place (r, tlt); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (4);
          auto left = r.removeFromLeft (r.getWidth() * 0.42f);
          place (left.removeFromTop (48), mod); left.removeFromTop (10); lnk->button.setBounds (left.removeFromTop (30));
          const int w = r.getWidth() / 2; place (r.removeFromLeft (w), att); place (r, rel); }
    }
private:
    Knob* dep {}, * sel {}, * shp {}, * lo {}, * hi {}, * tlt {}, * att {}, * rel {}; Combo* mod {}; Toggle* lnk {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* TurbulenciaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "DAMPER RESONANCES",
        [this] { return T ("LATENCIA ") + heq::theme::num (1000.0 * currentLatency() / fs, 1) + " ms"; },
        std::make_unique<TurbDisplay> (*this), std::make_unique<TurbPanel> (apvts), 1100, 720, 260);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TurbulenciaProcessor(); }
#endif
