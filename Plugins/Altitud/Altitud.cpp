// ============================================================================
//  Altitud Maxima L, by Hankins Studio
//  Limitador de master (referencia: FabFilter Pro-L 2).
//
//   - Limitador con lookahead: retencion del pico en la ventana de lookahead,
//     media movil de la misma longitud (rampa de ataque suave que llega justo
//     al pico) y release exponencial dependiente del programa.
//   - True peak: la deteccion usa el interpolador x4 de Caja Negra, asi
//     que tambien frena los picos entre muestras. El audio no se sobremuestrea:
//     en blanco la salida es identica a la entrada (solo retrasada).
//   - Ocho estilos, pre-clipper, enlace estereo, dither TPDF, audicion al
//     mismo nivel, medidas LUFS y simulador de streaming.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include "LoudnessMeter.h"
#include "LoudnessProfiles.h"
#include "VintageEQ.h"
#include "ScopeWindow.h"
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;
namespace ld = hs::loudness;

namespace ids
{
    static const juce::String gain { "lim_gain" }, ceiling { "lim_ceiling" }, style { "lim_style" }, release { "lim_release" },
        look { "lim_look" }, truePeak { "lim_tp" }, clip { "lim_clip" }, link { "lim_link" }, dither { "lim_dither" },
        audition { "lim_audition" }, sim { "lim_sim" }, platform { "lim_platform" };
}

static const juce::Colour kAccent = theme::bandColour (5);

// --- Estilos -------------------------------------------------------------------
struct StyleInfo { const char* name; double relMs, program, attackFrac, transient, nearClip; const char* tip; };
static const StyleInfo kStyles[] {
    { "Moderno",      120, 0.5, 1.00, 0.0, 0.0, "Transparente y natural incluso muy fuerte (el de uso general)" },
    { "Transparente", 250, 0.7, 1.00, 0.0, 0.0, "Lo más fiel al original, sin bombeo; bien en pop y rock" },
    { "Punch",         40, 0.1, 0.70, 0.0, 0.0, "Se nota más: pegada y algo de bombeo al apretar" },
    { "Dinámico",     100, 0.4, 0.90, 1.0, 0.0, "Realza los transitorios antes de limitar para conservar el golpe" },
    { "Equilibrado",   80, 0.4, 1.00, 0.0, 0.0, "Equilibrio entre volumen y transparencia" },
    { "Agresivo",      20, 0.1, 0.30, 0.0, 1.0, "Casi como un clipper: máximo volumen para electrónica o metal" },
    { "Bus",           60, 0.2, 0.50, 0.0, 0.3, "Pegamento y bombeo para buses y pistas; no busca ser transparente" },
    { "Seguro",       400, 0.9, 1.00, 0.0, 0.0, "Evita la distorsión a toda costa" },
};
static constexpr int kNumStyles = 8;

static std::vector<ld::Profile> streamingProfiles()
{
    std::vector<ld::Profile> v;
    for (auto& p : ld::profiles()) if (p.kind == ld::Kind::Normalization) v.push_back (p);
    return v;
}

static juce::AudioProcessorValueTreeState::ParameterLayout altitudLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    StringArray styles; for (auto& s : kStyles) styles.add (T (s.name));
    StringArray plats; for (auto& p : streamingProfiles()) plats.add (p.name);

    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::gain, 1 }, T ("Ganancia"), NormalisableRange<float> (0, 24, 0.01f), 0.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::ceiling, 1 }, T ("Techo"), NormalisableRange<float> (-12, 0, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::style, 1 }, T ("Estilo"), styles, 0));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::release, 1 }, "Release", NormalisableRange<float> (25, 400, 0.1f), 100.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::look, 1 }, "Lookahead", NormalisableRange<float> (0.5f, 10.0f, 0.01f), 2.0f,
             AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " ms"; })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::truePeak, 1 }, "True peak", true));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::clip, 1 }, T ("Pre-clipper"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::link, 1 }, T ("Enlace estéreo"), NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::dither, 1 }, "Dither", StringArray { "Apagado", "24 bits", "16 bits" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::audition, 1 }, T ("Audición al mismo nivel"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sim, 1 }, T ("Simular streaming"), false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::platform, 1 }, T ("Plataforma"), plats, 0));
    hs::addCommonParameters (l);
    return l;
}

// --- Presets ---------------------------------------------------------------------
using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> altitudPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Estilos: 0 Moderno, 1 Transparente, 2 Punch, 3 Dinamico, 4 Equilibrado, 5 Agresivo, 6 Bus, 7 Seguro.
    // Referencias: normas de entrega (Spotify -14 LUFS y -1 dBTP, -2 dBTP si se pasa de -14; Apple
    // -16 LUFS; EBU R128 -23 LUFS y -1 dBTP), y el uso del limitador en pistas como control de picos
    // de 2-6 dB (FabFilter Pro-L 2, manual).
    return {
        P ("Instrumento/Voz", "Picos de la voz",       { { gain, 3 }, { ceiling, -6 }, { style, 1 } }),
        P ("Instrumento/Voz", "Voz al frente",         { { gain, 5 }, { ceiling, -6 }, { style, 4 }, { release, 80 } }),
        P ("Instrumento/Voz", "Rap sin picos",         { { gain, 6 }, { ceiling, -4 }, { style, 2 }, { look, 1 } }),
        P ("Instrumento/Bombo", "Pegada sin picos",    { { gain, 4 }, { ceiling, -3 }, { style, 3 } }),
        P ("Instrumento/Bombo", "808 sin picos",       { { gain, 5 }, { ceiling, -3 }, { style, 2 } }),
        P ("Instrumento/Bombo", "Más fuerte (clipper)", { { gain, 5 }, { ceiling, -3 }, { style, 0 }, { clip, 50 } }),
        P ("Instrumento/Caja", "Picos fuera",          { { gain, 4 }, { ceiling, -4 }, { style, 3 } }),
        P ("Instrumento/Caja", "Caja aplastada",       { { gain, 8 }, { ceiling, -4 }, { style, 5 }, { clip, 30 } }),
        P ("Instrumento/Caja", "Recorte suave",        { { gain, 3 }, { ceiling, -4 }, { style, 0 }, { clip, 70 } }),
        P ("Instrumento/Bus de batería", "Pegamento",  { { gain, 5 }, { ceiling, -3 }, { style, 6 } }),
        P ("Instrumento/Bus de batería", "Pegada",     { { gain, 4 }, { ceiling, -3 }, { style, 3 } }),
        P ("Instrumento/Bus de batería", "Aplastada",  { { gain, 9 }, { ceiling, -3 }, { style, 5 }, { clip, 30 } }),
        P ("Instrumento/Bajo", "Nivel constante",      { { gain, 4 }, { ceiling, -6 }, { style, 4 } }),
        P ("Instrumento/Bajo", "Sub controlado",       { { gain, 3 }, { ceiling, -6 }, { style, 1 }, { release, 200 } }),
        P ("Instrumento/Bajo", "Slap sin picos",       { { gain, 5 }, { ceiling, -6 }, { style, 3 }, { look, 1 } }),
        P ("Instrumento/Guitarra acústica", "Rasgueo sin picos", { { gain, 3 }, { ceiling, -6 }, { style, 1 } }),
        P ("Instrumento/Guitarra acústica", "Punteo uniforme",  { { gain, 4 }, { ceiling, -6 }, { style, 4 } }),
        P ("Instrumento/Guitarra acústica", "Para el directo",  { { gain, 2 }, { ceiling, -3 }, { style, 7 } }),
        P ("Instrumento/Piano", "Picos del piano",     { { gain, 3 }, { ceiling, -6 }, { style, 1 } }),
        P ("Instrumento/Piano", "Piano pop",           { { gain, 5 }, { ceiling, -6 }, { style, 4 } }),
        P ("Instrumento/Piano", "Solo proteger",       { { gain, 0 }, { ceiling, -3 }, { style, 7 } }),
        P ("Tarea/Máster", "Máster moderno",          { { gain, 6 }, { ceiling, -1 }, { style, 0 } }),
        P ("Tarea/Máster", "Máster transparente",     { { gain, 6 }, { ceiling, -1 }, { style, 1 } }),
        P ("Tarea/Máster", "Fuerte y con pegada",     { { gain, 8 }, { ceiling, -1 }, { style, 2 }, { clip, 20 } }),
        P ("Tarea/Máster", "Club",                    { { gain, 10 }, { ceiling, -0.5f }, { style, 5 }, { clip, 40 } }),
        P ("Tarea/Máster", "Respetar la dinámica",    { { gain, 3 }, { ceiling, -1 }, { style, 3 } }),
        P ("Tarea/Streaming", "Listo para -14 LUFS",  { { gain, 5 }, { ceiling, -1 }, { style, 0 }, { sim, 1 }, { platform, 0 } }),
        P ("Tarea/Streaming", "Spotify fuerte (-2 dBTP)", { { gain, 8 }, { ceiling, -2 }, { style, 0 }, { sim, 1 }, { platform, 0 } }),
        P ("Tarea/Streaming", "Apple Music (-16 LUFS)", { { gain, 3 }, { ceiling, -1 }, { style, 1 }, { sim, 1 }, { platform, 1 } }),
        P ("Tarea/TV y radio", "Broadcast (-1 dBTP)",  { { gain, 0 }, { ceiling, -1 }, { style, 7 } }),
        P ("Tarea/TV y radio", "Cine y clásica: solo proteger", { { gain, 0 }, { ceiling, -1 }, { style, 7 } }),
        P ("Tarea/CD", "CD de 16 bits",                { { gain, 6 }, { ceiling, -0.3f }, { style, 0 }, { dither, 2 } }),
        P ("Tarea/Seguridad", "Proteger el bus",       { { gain, 0 }, { ceiling, -0.5f }, { style, 7 } }),
        P ("Tarea/Directo", "Picos en directo",        { { gain, 2 }, { ceiling, -1 }, { style, 4 }, { look, 1 } }),
        P ("Tarea/Color", "Pre-clipper y limitador",   { { gain, 7 }, { ceiling, -1 }, { style, 0 }, { clip, 60 } }),
    };
}

// ============================================================================
//  Motor del limitador
// ============================================================================
class Limiter
{
public:
    void prepare (double sampleRate, int maxLookSamples)
    {
        fs = sampleRate;
        tp.prepare (fs);
        cap = 1;
        while (cap < maxLookSamples + 64) cap <<= 1;
        req.assign ((size_t) cap, 0.0);
        held.assign ((size_t) cap, 0.0);
        dq.assign ((size_t) cap, 0);
        reset();
    }

    void reset()
    {
        tp.reset();
        std::fill (req.begin(), req.end(), 0.0);
        std::fill (held.begin(), held.end(), 0.0);
        for (auto& a : absDelay) a.fill (0.0);
        head = tail = 0; idx = 0; sum = 0; env = 0; sustain = 0; fastEnv = slowEnv = 0; tgS = 0; lastW = -1; adPos = 0;
    }

    // Retraso de la deteccion de true peak respecto al audio (muestras)
    static constexpr int tpDelay = 24;

    // Devuelve la reduccion (dB) para cada canal. Alineacion: el detector informa
    // del pico de la muestra t en t + 24; la reduccion se mantiene H = L + 1
    // muestras y se suaviza con una media de W <= H muestras; el audio va
    // retrasado D = 23 + H = L + 24 muestras, asi la reduccion completa llega
    // justo con el pico.
    inline void process (double l, double r, bool useTp, int L, double ceilDb, double linkAmt, const StyleInfo& st, double relMul,
                         double& grL, double& grR) noexcept
    {
        double pl, pr;
        if (useTp) { pl = tp.process (0, (float) l); pr = tp.process (1, (float) r); }
        else
        {
            // Mismo retraso que el detector de true peak
            absDelay[0][(size_t) adPos] = std::abs (l); absDelay[1][(size_t) adPos] = std::abs (r);
            const int rd = (adPos - (tpDelay - 1) + 32) & 31;
            pl = absDelay[0][(size_t) rd]; pr = absDelay[1][(size_t) rd];
            adPos = (adPos + 1) & 31;
        }
        const double ol = std::max (0.0, gainToDb (pl) - ceilDb), orr = std::max (0.0, gainToDb (pr) - ceilDb);
        const double mx = std::max (ol, orr);

        const int H = L + 1;
        const int W = juce::jlimit (1, H, (int) std::round (H * st.attackFrac));
        const int n = idx;

        // Maximo en la ventana H (deque monotona)
        req[(size_t) (n & (cap - 1))] = mx;
        while (tail > head && req[(size_t) (dq[(size_t) ((tail - 1) & (cap - 1))] & (cap - 1))] <= mx) --tail;
        dq[(size_t) (tail & (cap - 1))] = n; ++tail;
        while (dq[(size_t) (head & (cap - 1))] <= n - H) ++head;
        const double hold = req[(size_t) (dq[(size_t) (head & (cap - 1))] & (cap - 1))];

        // Media movil de W muestras
        held[(size_t) (n & (cap - 1))] = hold;
        if (W != lastW)
        {
            sum = 0;
            for (int k = 0; k < W && n - k >= 0; ++k) sum += held[(size_t) ((n - k) & (cap - 1))];
            lastW = W;
        }
        else
        {
            sum += hold;
            if (n >= W) sum -= held[(size_t) ((n - W) & (cap - 1))];
        }
        const double smoothed = std::max (0.0, sum / W);

        // Release dependiente del programa
        const double sc = std::exp (-1.0 / (1.5 * fs));
        sustain = sc * sustain + (1.0 - sc) * (smoothed > 1.0 ? 1.0 : 0.0);
        const double rel = st.relMs * relMul * (1.0 + 3.0 * st.program * sustain);
        const double rc = std::exp (-1.0 / (0.001 * rel * fs));
        env = smoothed > env ? smoothed : smoothed + rc * (env - smoothed);
        ++idx;

        // Enlace estereo: 100 % = misma reduccion en los dos canales
        grL = grR = env;
        if (linkAmt < 0.999)
        {
            grL = env - (1.0 - linkAmt) * std::min (env, mx - ol);
            grR = env - (1.0 - linkAmt) * std::min (env, mx - orr);
        }
    }

    // Realce de transitorios para el estilo Dinamico (antes de limitar)
    inline double transientGainDb (double x) noexcept
    {
        const double a = std::abs (x);
        // Rapido (0,5 ms) frente a lento (40 ms), los dos con la misma caida (20 ms): con un sonido
        // sostenido coinciden y no se toca nada. Antes el rapido caia en 2 ms entre cresta y cresta
        // y la ganancia seguia la forma de onda (distorsion y aliasing, sobre todo en graves).
        const double af = 1.0 - std::exp (-1.0 / (0.0005 * fs)), as = 1.0 - std::exp (-1.0 / (0.040 * fs));
        const double cr = std::exp (-1.0 / (0.020 * fs)), cg = 1.0 - std::exp (-1.0 / (0.002 * fs));
        fastEnv = a > fastEnv ? fastEnv + af * (a - fastEnv) : cr * fastEnv;
        slowEnv = a > slowEnv ? slowEnv + as * (a - slowEnv) : cr * slowEnv;
        const double d = gainToDb (fastEnv + 1e-9) - gainToDb (slowEnv + 1e-9);
        tgS += cg * (juce::jlimit (0.0, 3.0, 0.5 * d) - tgS);   // la ganancia se suaviza (2 ms)
        return tgS;
    }

    static double gainToDb (double g) { return g > 1e-10 ? 20.0 * std::log10 (g) : -200.0; }

private:
    double fs = 48000.0;
    hs::meter::TruePeak tp;
    int cap = 1024, head = 0, tail = 0, idx = 0;
    std::vector<double> req, held;
    std::array<std::array<double, 32>, 2> absDelay {};
    int adPos = 0, lastW = -1;
    std::vector<int> dq;
    double sum = 0, env = 0, sustain = 0, fastEnv = 0, slowEnv = 0, tgS = 0;
};

// Recortador suave: lineal hasta "knee" por debajo del techo y curva hasta el techo
static inline double softClip (double x, double t)
{
    const double a = std::abs (x), k = 0.7 * t;
    if (a <= k) return x;
    const double y = k + (t - k) * std::tanh ((a - k) / (t - k));
    return x < 0 ? -y : y;
}

// ============================================================================
struct Frame { float in = 0, out = 0, gr = 0; };

class AltitudProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    static constexpr int frames = 32768, frameLen = 128;   // ~87 s a 48 kHz: cabe la vista de 30 s

    AltitudProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "Altitud", altitudLayout())
    {
        presets = std::make_unique<hs::PresetManager> (*this, altitudPresets(), "Altitud Maxima L");
        presets->onLoaded = [this] { resetPending = true; };
    }

    float v (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    bool bv (const juce::String& id) const { return v (id) > 0.5f; }

    int lookSamples() const { return juce::jlimit (1, maxLook, juce::roundToInt (v (ids::look) * 0.001 * fs.load())); }
    int latency() const { return lookSamples() + Limiter::tpDelay + osLat; }

    ld::Profile platform() const
    {
        const auto ps = streamingProfiles();
        return ps[(size_t) juce::jlimit (0, (int) ps.size() - 1, juce::roundToInt (v (ids::platform)))];
    }

    // Lo que la plataforma haria con el nivel actual (dB)
    double platformGain() const
    {
        const auto p = platform();
        const double integ = meter.integrated.load();
        if (integ < -69.0) return 0.0;
        double g = p.target - integ;
        if (g > 0 && ! p.turnsUpQuiet) g = 0;
        if (g > 0) g = std::min (g, p.maxTruePeak - meter.truePeakMax.load());   // no sube por encima del true peak permitido
        return std::max (g, -30.0);
    }

    void prepareToPlay (double sr, int bs) override
    {
        fs.store (sr);
        maxLook = juce::roundToInt (0.0105 * sr) + 1;
        const int nCh = juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels()));
        lim.prepare (sr, maxLook);
        dlen = 1; while (dlen < maxLook + Limiter::tpDelay + 8) dlen <<= 1;
        for (auto& d : delay) d.assign ((size_t) dlen, 0.0f);
        dpos = 0;
        // Recorte suave sobremuestreado x4 (fase lineal): a la frecuencia normal el recorte
        // generaba armonicos que se plegaban por debajo de Nyquist (aliasing)
        clipOs = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) nCh, (size_t) 2,
                    juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        clipOs->initProcessing ((size_t) juce::jmax (bs, 512));
        osLat = juce::roundToInt (clipOs->getLatencyInSamples());
        for (auto& d : clipDly) d.assign ((size_t) juce::jmax (1, osLat), 0.0f);
        clipDpos = 0;
        inPk.assign ((size_t) juce::jmax (bs, 512), 0.0f);
        meter.prepare (sr);
        output.prepare (sr, juce::jmax (bs, 512), nCh);
        output.requestStructure ({ juce::roundToInt (v (ids::style)), lookSamples(), clipWanted() ? 1 : 0 });
        output.snapStructure();
        const int lat = latency();
        reported = lat;
        setLatencySamples (lat);
        simGain = 1.0f; inGain = -1.0f;
    }

    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto& o = l.getMainOutputChannelSet();
        return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int nCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
        for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
        if (nCh == 0) return;
        // estilo y lookahead cambian con fundido: el lookahead cambia la latencia, y cambiarla
        // con el audio en marcha daba un salto (clic)
        output.requestStructure ({ juce::roundToInt (v (ids::style)), lookSamples(), clipWanted() ? 1 : 0 });
        const int lat = output.structure (1) + Limiter::tpDelay + osLat;
        if (lat != reported.load()) { reported = lat; triggerAsyncUpdate(); }
        output.setLatency (lat);
        output.process (buffer, nCh, bv (hs::cid::bypass), bv (hs::cid::autoGain), bv (hs::cid::delta),
                        [&] (juce::AudioBuffer<float>& b) { processInner (b, nCh); }, bv (hs::cid::phase), juce::roundToInt (apvts.getRawParameterValue (hs::cid::channel)->load()));
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh)
    {
        if (resetPending.exchange (false)) { lim.reset(); inGain = -1.0f; if (clipOs) clipOs->reset(); for (auto& d : clipDly) std::fill (d.begin(), d.end(), 0.0f); }
        const int n = buffer.getNumSamples();
        float* L = buffer.getWritePointer (0);
        float* R = nCh > 1 ? buffer.getWritePointer (1) : nullptr;

        const auto& st = kStyles[juce::jlimit (0, kNumStyles - 1, output.structure (0))];
        const double ceilDb = v (ids::ceiling), ceilLin = juce::Decibels::decibelsToGain (ceilDb);
        const float gTarget = juce::Decibels::decibelsToGain (v (ids::gain));
        const bool useTp = bv (ids::truePeak);
        const int look = output.structure (1);
        const double relMul = v (ids::release) / 100.0, link = v (ids::link) / 100.0;
        const double clipAmt = v (ids::clip) / 100.0 + st.nearClip * 0.5;
        const double clipT = ceilLin * juce::Decibels::decibelsToGain (6.0 * (1.0 - juce::jmin (1.0, clipAmt)));
        const int dith = juce::roundToInt (v (ids::dither));
        const double q = dith == 2 ? 1.0 / 32768.0 : (dith == 1 ? 1.0 / 8388608.0 : 0.0);
        if (inGain < 0) inGain = gTarget;
        const float gStep = (gTarget - inGain) / (float) n;
        const int D = look + Limiter::tpDelay;
        double grMax = 0;

        // 1) ganancia de entrada y transitorios (frecuencia normal)
        const int nPk = juce::jmin (n, (int) inPk.size());
        for (int i = 0; i < n; ++i)
        {
            inGain += gStep;
            double xl = L[i] * inGain, xr = (R != nullptr ? R[i] : L[i]) * inGain;
            if (i < nPk) inPk[(size_t) i] = (float) std::max (std::abs ((double) L[i]), R != nullptr ? std::abs ((double) R[i]) : 0.0);
            if (st.transient > 0)
            {
                const double tg = juce::Decibels::decibelsToGain (lim.transientGainDb (0.5 * (xl + xr)) * st.transient);
                xl *= tg; xr *= tg;
            }
            L[i] = (float) xl; if (R != nullptr) R[i] = (float) xr;
        }
        // 2) recorte suave sobremuestreado x4; sin recorte, el mismo retraso (la latencia no cambia)
        {
            const int nc = R != nullptr ? 2 : 1, Ld = (int) clipDly[0].size();
            const bool clipping = output.structure (2) == 1 && clipOs != nullptr;
            int p = clipDpos;
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < nc; ++c)
                {
                    float* x = c == 0 ? L : R; const float in = x[i];
                    if (osLat > 0) { if (! clipping) x[i] = clipDly[(size_t) c][(size_t) p]; clipDly[(size_t) c][(size_t) p] = in; }
                }
                if (++p >= Ld) p = 0;
            }
            clipDpos = p;
            if (clipping)
            {
                float* ptrs[2] { L, R != nullptr ? R : L };
                juce::dsp::AudioBlock<float> blk (ptrs, (size_t) nc, (size_t) n);
                auto up = clipOs->processSamplesUp (blk);
                const double t = clipT;
                for (size_t c = 0; c < up.getNumChannels(); ++c)
                {
                    auto* x = up.getChannelPointer (c);
                    for (size_t k = 0; k < up.getNumSamples(); ++k) x[k] = (float) softClip (x[k], t);
                }
                clipOs->processSamplesDown (blk);
            }
        }
        juce::ignoreUnused (clipAmt);
        for (int i = 0; i < n; ++i)
        {
            double xl = L[i], xr = (R != nullptr ? R[i] : L[i]);
            const double inPeak = i < nPk ? (double) inPk[(size_t) i] : 0.0;

            double grl, grr;
            lim.process (xl, xr, useTp, look, ceilDb, link, st, relMul, grl, grr);

            // Retraso del audio: lookahead + retraso del detector de true peak
            delay[0][(size_t) dpos] = (float) xl; delay[1][(size_t) dpos] = (float) xr;
            const int rd = (dpos - D + dlen) & (dlen - 1);
            dpos = (dpos + 1) & (dlen - 1);
            double yl = delay[0][(size_t) rd] * juce::Decibels::decibelsToGain (-grl);
            double yr = delay[1][(size_t) rd] * juce::Decibels::decibelsToGain (-grr);

            // Red de seguridad para picos de muestra
            if (std::abs (yl) > ceilLin) yl = yl > 0 ? ceilLin : -ceilLin;
            if (std::abs (yr) > ceilLin) yr = yr > 0 ? ceilLin : -ceilLin;

            silentRun = inPeak > 0.0 ? 0 : silentRun + 1;
            if (q > 0 && silentRun < (int) (0.25 * fs.load()))   // en silencio digital, el dither se calla (como Pro-L)
            {
                yl = std::round ((yl + q * (rng.nextDouble() - rng.nextDouble())) / q) * q;
                yr = std::round ((yr + q * (rng.nextDouble() - rng.nextDouble())) / q) * q;
            }
            L[i] = (float) yl;
            if (R != nullptr) R[i] = (float) yr;

            const double g = std::max (grl, grr);
            grMax = std::max (grMax, g);
            pushFrame (inPeak * inGain, std::max (std::abs (yl), std::abs (yr)), g);
        }
        currentGR = (float) grMax;

        // Medida de la salida (antes del simulador y de la audicion)
        meter.process (L, R, n);

        // Audicion al mismo nivel y simulador de streaming (solo escucha)
        float post = 1.0f;
        if (bv (ids::audition)) post /= gTarget;
        const float simT = bv (ids::sim) ? (float) juce::Decibels::decibelsToGain (platformGain()) : 1.0f;
        // rampa por muestra a velocidad fija (llega exacta): igual con cualquier tamano de bloque
        const float step = 1.0f / (0.2f * (float) fs.load());
        float s = simGain;
        for (int i = 0; i < n; ++i)
        {
            s += juce::jlimit (-step, step, simT - s);
            for (int c = 0; c < nCh; ++c) buffer.getWritePointer (c)[i] *= post * s;
        }
        simGain = s;
    }

    void pushFrame (double in, double out, double gr)
    {
        fIn = std::max (fIn, (float) in); fOut = std::max (fOut, (float) out); fGr = std::max (fGr, (float) gr);
        if (++fCount >= frameLen)
        {
            const int w = frameWrite.load (std::memory_order_relaxed);
            scope[(size_t) w] = { fIn, fOut, fGr };
            frameWrite.store ((w + 1) % frames, std::memory_order_release);
            fIn = fOut = fGr = 0; fCount = 0;
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return juce::String::fromUTF8 ("Altitud Máxima L"); }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return presets->getNumPrograms(); }
    int getCurrentProgram() override { return presets->getCurrentProgram(); }
    void setCurrentProgram (int i) override { if (i != presets->getCurrentProgram()) presets->loadProgram (i); }
    const juce::String getProgramName (int i) override { return presets->getProgramName (i); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (hs::cid::bypass); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size))
            if (x->hasTagName (apvts.state.getType())) hs::replaceStateExact (apvts, juce::ValueTree::fromXml (*x));
        resetPending = true;
    }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<double> fs { 48000.0 };
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;
    hs::meter::LoudnessMeter meter;
    std::array<Frame, frames> scope {};
    std::atomic<int> frameWrite { 0 };
    std::atomic<float> currentGR { 0 };
    std::atomic<bool> resetPending { false };

private:
    void handleAsyncUpdate() override { setLatencySamples (reported.load()); }

    Limiter lim;
    std::array<std::vector<float>, 2> delay;
    int silentRun = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> clipOs;
    std::array<std::vector<float>, 2> clipDly;
    std::vector<float> inPk;
    int osLat = 0, clipDpos = 0;
    bool clipWanted() const { return v (ids::clip) > 0.05f || kStyles[juce::jlimit (0, kNumStyles - 1, juce::roundToInt (v (ids::style)))].nearClip > 0.0; }
    int dlen = 1024, dpos = 0, maxLook = 512;
    std::atomic<int> reported { 0 };
    float inGain = -1.0f, simGain = 1.0f;
    juce::Random rng;
    float fIn = 0, fOut = 0, fGr = 0;
    int fCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AltitudProcessor)
};

// ============================================================================
//  Interfaz
// ============================================================================
class AltitudDisplay : public juce::Component, private juce::Timer
{
public:
    explicit AltitudDisplay (AltitudProcessor& p) : proc (p), window (p.apvts.state)
    {
        setOpaque (true); planeImage = theme::plane(); startTimerHz (30);
        addAndMakeVisible (window);
    }
    void resized() override
    {
        auto a = getLocalBounds().toFloat().reduced (12, 10);
        a.removeFromRight (264);
        window.setBounds (juce::Rectangle<float> (a.getX() + 262.0f, a.getY() - 1.0f, 168.0f, 18.0f).toNearestInt());
    }
    ~AltitudDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (theme::displayTop(), 0, 0, theme::displayBottom(), 0, r.getHeight(), false);
        g.setGradientFill (bg);
        g.fillRect (r);
        if (planeImage.isValid())
        {
            const float s = r.getHeight() * 0.8f;
            g.setOpacity (heq::theme::kSceneOpacity);
            g.drawImage (planeImage, juce::Rectangle<float> (s * 1.4f, s).withCentre ({ r.getWidth() * 0.4f, r.getCentreY() }), juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
        }
        auto a = r.reduced (12, 10);
        auto meters = a.removeFromRight (250);
        a.removeFromRight (14);
        paintWave (g, a);
        paintMeters (g, meters);
    }

private:
    static float y (juce::Rectangle<float> a, double db) { return a.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 36.0) / 36.0) * a.getHeight(); }

    void paintWave (juce::Graphics& g, juce::Rectangle<float> a)
    {
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        auto titleRow = a.removeFromTop (16);
        g.drawText (T ("ENTRADA · SALIDA · REDUCCIÓN"), titleRow, juce::Justification::centredLeft);
        a.removeFromTop (4);
        auto plot = a.withTrimmedRight (30);
        {
            auto lg = titleRow.withTrimmedRight (30);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (theme::bandColour (0)); g.drawText (T ("— REDUCCIÓN (0-12 dB)"), lg.removeFromRight (150), juce::Justification::centredRight);
            g.setColour (kAccent); g.drawText (T ("■ SALIDA"), lg.removeFromRight (80), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.7f)); g.drawText (T ("— ENTRADA"), lg.removeFromRight (90), juce::Justification::centredRight);
        }
        g.setFont (theme::font (9.5f, 600));
        for (int db = 0; db >= -36; db -= 6)
        {
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawHorizontalLine ((int) y (plot, db), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 3, y (plot, db) - 7, 28, 14), juce::Justification::centredLeft);
        }
        const int w = proc.frameWrite.load (std::memory_order_acquire);
        const int count = juce::jmax (2, (int) plot.getWidth() / 2);
        juce::Path pin, pout, pgr;
        pin.startNewSubPath (plot.getRight(), plot.getBottom());
        pout.startNewSubPath (plot.getRight(), plot.getBottom());
        hs::forEachScopeColumn (proc.scope, w, window.seconds(), proc.fs.load(), AltitudProcessor::frameLen, count,
            [&] (int i, float fin, float fout, float fgr)
            {
                const float x = plot.getRight() - (float) i * plot.getWidth() / (float) (count - 1);
                pin.lineTo (x, y (plot, juce::Decibels::gainToDecibels (fin, -100.0f)));
                pout.lineTo (x, y (plot, juce::Decibels::gainToDecibels (fout, -100.0f)));
                const float gy = plot.getY() + juce::jlimit (0.0f, 1.0f, fgr / 12.0f) * plot.getHeight() * 0.5f;
                if (i == 0) pgr.startNewSubPath (x, gy); else pgr.lineTo (x, gy);
            });
        pin.lineTo (plot.getX(), plot.getBottom()); pin.closeSubPath();
        pout.lineTo (plot.getX(), plot.getBottom()); pout.closeSubPath();
        g.setColour (kAccent.withAlpha (0.45f)); g.fillPath (pout);
        g.setColour (theme::paper.withAlpha (0.10f)); g.fillPath (pin);
        g.setColour (theme::paper.withAlpha (0.55f)); g.strokePath (pin, juce::PathStrokeType (0.8f));
        g.setColour (theme::bandColour (0)); g.strokePath (pgr, juce::PathStrokeType (2.0f));

        const double ceil = proc.v (ids::ceiling);
        const float cy = y (plot, ceil);
        const float dashes[] { 6.0f, 4.0f };
        g.setColour (theme::bandColour (2));
        g.drawDashedLine ({ plot.getX(), cy, plot.getRight(), cy }, dashes, 2, 1.2f);
        g.setFont (theme::font (9.5f, 700, 0.1f));
        g.drawText (T ("TECHO ") + heq::theme::num (ceil, 1) + (proc.bv (ids::truePeak) ? " dBTP" : " dBFS"),
                    juce::Rectangle<float> (plot.getX() + 6, cy + 2, 180, 14), juce::Justification::centredLeft);
    }

    // ------------------------------------------------------------------
    //  Pantalla de vuelo: cinta de altitud = pico de salida (dBTP),
    //  techo con barras rojas y blancas, barra de reduccion al lado y
    //  la sonoridad en casillas debajo.
    // ------------------------------------------------------------------
    void paintMeters (juce::Graphics& g, juce::Rectangle<float> a)
    {
        using juce::Colour;
        auto& m = proc.meter;
        auto num = [] (double x) { return x <= -99 ? juce::String ("-") : heq::theme::num (x, 1); };
        const double ceil = proc.v (ids::ceiling);
        const bool tpOn = proc.bv (ids::truePeak);

        // pico de salida reciente (~0,1 s)
        {
            const int N = AltitudProcessor::frames, w = proc.frameWrite.load (std::memory_order_acquire);
            float pk = 0.0f;
            for (int i = 0; i < 40; ++i) pk = std::max (pk, proc.scope[(size_t) ((w - 1 - i + N) % N)].out);
            const float db = juce::Decibels::gainToDecibels (pk, -100.0f);
            tapeDb = db > tapeDb ? db : tapeDb + 0.12f * (db - tapeDb);
            if (tapeDb < -60.0f) tapeDb = -60.0f;
        }
        held = std::max (proc.currentGR.load(), held * 0.9f);

        auto top = a.removeFromTop (a.getHeight() * 0.62f);
        auto gr = top.removeFromRight (64); top.removeFromRight (10);
        auto tape = top;

        // --- cinta de altitud ---
        g.setColour (theme::paper.withAlpha (0.6f)); g.setFont (theme::font (9.0f, 700, 0.16f));
        g.drawText (tpOn ? T ("PICO SALIDA · dBTP") : T ("PICO SALIDA · dBFS"), tape.removeFromTop (14), juce::Justification::centredLeft);
        tape.removeFromTop (4);
        g.setColour (Colour (0xff0b1724)); g.fillRect (tape);
        g.setColour (Colour (0xff8c98a3)); g.drawRect (tape, 1.2f);
        const float pxPerDb = tape.getHeight() / 30.0f;   // ventana de 30 dB
        // la cinta sigue al pico, pero el techo nunca sale de la vista
        const float centre = juce::jlimit ((float) ceil - 12.0f, (float) ceil + 4.0f, tapeDb);
        auto yOf = [&] (float db) { return tape.getCentreY() - (db - centre) * pxPerDb; };
        {
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (tape.reduced (1).toNearestInt());
            // techo: barras rojas y blancas desde el techo hacia arriba
            const float cy = yOf ((float) ceil);
            auto pole = juce::Rectangle<float> (tape.getRight() - 12, tape.getY(), 10, juce::jmax (0.0f, cy - tape.getY()));
            for (float yy = cy - 8; yy > tape.getY() - 8; yy -= 8)
            {
                g.setColour (((int) ((cy - yy) / 8.0f)) % 2 ? Colour (0xfff4f1ea) : Colour (0xffe03b3b));
                g.fillRect (pole.getX(), yy, pole.getWidth(), 8.0f);
            }
            g.setColour (Colour (0x26e03b3b)); g.fillRect (tape.withBottom (cy).withTrimmedRight (12));
            g.setColour (Colour (0xffe03b3b)); g.drawLine (tape.getX(), cy, tape.getRight(), cy, 2.0f);
            // escala
            g.setFont (theme::font (11.0f, 700));
            for (int db = 6; db >= -60; --db)
            {
                const float yy = yOf ((float) db);
                if (yy < tape.getY() - 10 || yy > tape.getBottom() + 10) continue;
                const bool major = db % 3 == 0;
                g.setColour (theme::paper.withAlpha (major ? 0.9f : 0.45f));
                g.drawHorizontalLine ((int) yy, tape.getX() + 1, tape.getX() + (major ? 14.0f : 8.0f));
                if (major) g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (tape.getX() + 18, yy - 7, 40, 14), juce::Justification::centredLeft);
            }
            // marca del maximo (pico mas alto medido)
            const double tpMax = m.truePeakMax.load();
            if (tpMax > -99)
            {
                const float yy = yOf ((float) tpMax);
                juce::Path bug; bug.addTriangle (tape.getX() + 1, yy, tape.getX() + 9, yy - 5, tape.getX() + 9, yy + 5);
                g.setColour (Colour (0xff35c4d6)); g.fillPath (bug);
            }
        }
        // ventana de lectura (fija en el centro)
        {
            const bool over = tapeDb > ceil + 0.05f;
            auto win = juce::Rectangle<float> (tape.getX() - 4, tape.getCentreY() - 16, tape.getWidth() - 10, 32);
            juce::Path p; p.addRectangle (win); p.addTriangle (win.getRight(), win.getCentreY() - 7, win.getRight() + 8, win.getCentreY(), win.getRight(), win.getCentreY() + 7);
            g.setColour (juce::Colours::black); g.fillPath (p);
            g.setColour (over ? Colour (0xffe03b3b) : Colour (0xfff2b544)); g.strokePath (p, juce::PathStrokeType (1.6f));
            g.setColour (over ? Colour (0xffff6b6b) : theme::paper); g.setFont (theme::font (19.0f, 700));
            g.drawText (tapeDb <= -59.9f ? juce::String ("-") : heq::theme::num (tapeDb, 1), win.reduced (6, 0), juce::Justification::centredRight);
        }

        // --- reduccion (como un variometro): barra que baja desde arriba ---
        g.setColour (theme::paper.withAlpha (0.6f)); g.setFont (theme::font (9.0f, 700, 0.16f));
        g.drawText (T ("RED."), gr.removeFromTop (14), juce::Justification::centred);
        gr.removeFromTop (4);
        auto grNum = gr.removeFromBottom (34);
        g.setColour (Colour (0xff0b1724)); g.fillRect (gr);
        g.setColour (Colour (0xff8c98a3)); g.drawRect (gr, 1.2f);
        auto barArea = gr.reduced (16, 4).withTrimmedRight (0);
        const float frac = juce::jlimit (0.0f, 1.0f, held / 12.0f);
        g.setColour (theme::bandColour (0)); g.fillRect (barArea.withHeight (barArea.getHeight() * frac));
        g.setFont (theme::font (9.0f, 600));
        for (int db = 0; db <= 12; db += 3)
        {
            const float yy = barArea.getY() + barArea.getHeight() * db / 12.0f;
            g.setColour (theme::paper.withAlpha (0.6f)); g.drawHorizontalLine ((int) yy, gr.getX() + 2, gr.getX() + 10);
            g.drawText (juce::String (db), juce::Rectangle<float> (gr.getRight() - 16, yy - 6, 14, 12), juce::Justification::centredRight);
        }
        g.setColour (theme::bandColour (0)); g.setFont (theme::font (20.0f, 700));
        g.drawText (heq::theme::num (held, 1), grNum.removeFromTop (22), juce::Justification::centred);
        g.setColour (theme::paper.withAlpha (0.6f)); g.setFont (theme::font (9.0f, 700, 0.1f));
        g.drawText ("dB", grNum, juce::Justification::centred);

        // --- casillas de sonoridad ---
        a.removeFromTop (10);
        auto boxes = a.removeFromTop (52);
        auto cell = [&] (juce::Rectangle<float> b, const juce::String& lab, const juce::String& val, const juce::String& unit)
        {
            b = b.reduced (2, 0);
            g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRect (b);
            g.setColour (Colour (0xff8c98a3).withAlpha (0.7f)); g.drawRect (b, 1.0f);
            g.setColour (theme::paper.withAlpha (0.6f)); g.setFont (theme::font (8.5f, 700, 0.12f));
            g.drawText (lab, b.removeFromTop (16), juce::Justification::centred);
            g.setColour (Colour (0xff5fe08a)); g.setFont (theme::font (16.0f, 700));
            g.drawText (val, b.removeFromTop (20), juce::Justification::centred);
            g.setColour (theme::paper.withAlpha (0.55f)); g.setFont (theme::font (8.5f, 700, 0.1f));
            g.drawText (unit, b, juce::Justification::centred);
        };
        const float cw = boxes.getWidth() / 3.0f;
        cell (boxes.removeFromLeft (cw), T ("CORTO"), num (m.shortTerm.load()), "LUFS");
        cell (boxes.removeFromLeft (cw), T ("INTEGRADA"), num (m.integrated.load()), "LUFS");
        cell (boxes, "LRA", num (m.lra.load()), "LU");

        // --- simulador de streaming ---
        a.removeFromTop (8);
        const auto p = proc.platform();
        const double pg = proc.platformGain();
        auto sb = a.withHeight (juce::jmin (54.0f, a.getHeight()));
        g.setColour (theme::paper.withAlpha (0.12f)); g.fillRoundedRectangle (sb, 6.0f);
        auto box = sb.reduced (10, 5);
        g.setColour (theme::bandColour (4)); g.setFont (theme::font (9.5f, 700, 0.14f));
        g.drawText (p.name.toUpperCase() + (proc.bv (ids::sim) ? T (" · SIMULANDO") : juce::String()), box.removeFromTop (14), juce::Justification::centredLeft);
        g.setColour (theme::paper); g.setFont (theme::font (11.0f, 600));
        juce::String txt;
        if (m.integrated.load() < -69) txt = T ("Reproduce para saber qué hará la plataforma");
        else if (std::abs (pg) < 0.5) txt = T ("Lo dejará prácticamente igual");
        else if (pg < 0) txt = T ("Lo bajará ") + num (-pg) + T (" dB: ese volumen extra no se aprovecha");
        else txt = T ("Lo subirá ") + num (pg) + " dB";
        g.drawFittedText (txt, box.toNearestInt(), juce::Justification::topLeft, 2);
    }

    float tapeDb = -60.0f;

    void timerCallback() override { repaint(); }

    AltitudProcessor& proc;
    hs::ScopeWindowSelector window;
    juce::Image planeImage;
    float held = 0;
};

class AltitudPanel : public vintage::ModePanel
{
public:
    explicit AltitudPanel (juce::AudioProcessorValueTreeState& s, AltitudProcessor& p) : ModePanel (s), proc (p)
    {
        const auto c = kAccent;
        gain = knob (ids::gain, T ("GANANCIA"), c, T ("Cuánto empujas contra el techo: más ganancia, más volumen y más limitación"));
        ceil = knob (ids::ceiling, T ("TECHO"), c, T ("Nivel máximo de salida. Con true peak, -1 dBTP es lo habitual para streaming"));
        style = combo (ids::style, T ("ESTILO"), T ("Carácter del limitador"));
        juce::StringArray st; for (auto& x : kStyles) st.add (T (x.name));
        style->box->setItems (st);
        rel = knob (ids::release, "RELEASE", c, T ("Escala el release del estilo: menos = más volumen y bombeo; más = más transparente"));
        look = knob (ids::look, "LOOKAHEAD", c, T ("Cuánto se adelanta: más = más suave en los transitorios (añade latencia)"));
        clip = knob (ids::clip, "PRE-CLIPPER", theme::bandColour (1), T ("Recorta suavemente los picos más cortos antes del limitador: más volumen con menos bombeo"));
        link = knob (ids::link, T ("ENLACE"), theme::neutral(), T ("100 %: la misma reducción en los dos canales (la imagen no se mueve)"));
        tp = toggle (ids::truePeak, "TRUE PEAK", c, T ("Frena también los picos entre muestras que aparecen al convertir o codificar"));
        aud = toggle (ids::audition, T ("MISMO NIVEL"), theme::fg(), T ("Escucha con la ganancia compensada para juzgar el sonido y no el volumen"));
        dith = combo (ids::dither, "DITHER", T ("Solo al exportar a 16 o 24 bits, en el último plugin de la cadena"));
        dith->box->setItems ({ "Apagado", "24 bits", "16 bits" });
        plat = combo (ids::platform, T ("PLATAFORMA"), T ("Plataforma para el simulador"));
        juce::StringArray ps; for (auto& x : streamingProfiles()) ps.add (x.name);
        plat->box->setItems (ps);
        sim = toggle (ids::sim, T ("SIMULAR"), theme::bandColour (4), T ("Escucha cómo sonará tras la normalización de la plataforma"));
        styleTip.setFont (theme::font (10.5f, 500));
        styleTip.setColour (juce::Label::textColourId, theme::fg().withAlpha (0.75f));
        styleTip.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (styleTip);
        startTimerHz (5);
    }

    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("LIMITADOR"), kAccent);
        ui::paintGroup (g, g2, T ("CARÁCTER"), kAccent);
        ui::paintGroup (g, g3, T ("ENTREGA Y ESCUCHA"));
    }

    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const int gap = 12;
        const float t = (float) p.getWidth() - 2 * gap;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.30f)); p.removeFromLeft (gap);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.40f)); p.removeFromLeft (gap);
        g3 = p;
        auto in = [] (juce::Rectangle<int> r) { return r.reduced (10, 14).withTrimmedTop (4); };
        { auto r = in (g1); tp->button.setBounds (r.removeFromBottom (28).withSizeKeepingCentre (juce::jmin (r.getWidth(), 130), 26));
          const int w = r.getWidth() / 2; place (r.removeFromLeft (w), gain); place (r, ceil); }
        { auto r = in (g2); auto top = r.removeFromTop (48); place (top.removeFromLeft (top.getWidth() / 2), style);
          styleTip.setBounds (top.withTrimmedLeft (8).withTrimmedTop (4));
          r.removeFromTop (6); const int w = r.getWidth() / 4;
          place (r.removeFromLeft (w), rel); place (r.removeFromLeft (w), look); place (r.removeFromLeft (w), clip); place (r, link); }
        { auto r = in (g3); place (r.removeFromTop (48), plat); r.removeFromTop (8);
          auto row = r.removeFromTop (28); sim->button.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (4, 0)); aud->button.setBounds (row.reduced (4, 0));
          r.removeFromTop (12); place (r.removeFromTop (48), dith); }
    }

private:
    void timerCallback()
    {
        const auto& st = kStyles[juce::jlimit (0, kNumStyles - 1, juce::roundToInt (proc.v (ids::style)))];
        styleTip.setText (T (st.tip), juce::dontSendNotification);
    }
    struct TimerHolder : juce::Timer { std::function<void()> f; void timerCallback() override { f(); } };
    void startTimerHz (int hz) { timer.f = [this] { timerCallback(); }; timer.startTimerHz (hz); }

    AltitudProcessor& proc;
    TimerHolder timer;
    Knob* gain {}, * ceil {}, * rel {}, * look {}, * clip {}, * link {};
    Combo* style {}, * dith {}, * plat {};
    Toggle* tp {}, * aud {}, * sim {};
    juce::Label styleTip;
    juce::Rectangle<int> g1, g2, g3;
};

class AltitudEditor : public juce::AudioProcessorEditor
{
public:
    explicit AltitudEditor (AltitudProcessor& p) : AudioProcessorEditor (&p), proc (p), display (p), panel (p.apvts, p)
    {
        setLookAndFeel (&lnf);
        presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
        addAndMakeVisible (*presetBar);
        addAndMakeVisible (display);
        addAndMakeVisible (panel);
        setResizable (true, true);
        setResizeLimits (1000, 660, 1800, 1150);
        setSize (1100, 720);
        sendLookAndFeelChange();
    }
    ~AltitudEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg());
        ui::paintHeader (g, header, juce::String::fromUTF8 ("ALTITUD MÁXIMA L"));
        g.setColour (theme::fg().withAlpha (0.7f));
        g.setFont (theme::font (10.5f, 600, 0.1f));
        g.drawText (T ("LATENCIA ") + heq::theme::num (1000.0 * proc.latency() / proc.fs.load(), 1) + " ms",
                    header.reduced (20, 0).withTrimmedRight (250).withTrimmedBottom (8), juce::Justification::centredRight);
        g.setColour (theme::fg());
        g.fillRect (0, panelArea.getY(), getWidth(), 2);
        g.setColour (theme::fg().withAlpha (0.5f));
        g.fillRect (0, panelArea.getY() + 4, getWidth(), 1);
        ui::paintFooter (g, getLocalBounds());
    }

    void resized() override
    {
        auto a = getLocalBounds();
        header = a.removeFromTop (70);
        presetBar->setBounds (a.removeFromTop (40));
        panelArea = a.removeFromBottom (270);
        display.setBounds (a);
        panel.setBounds (panelArea.reduced (14, 0).withTrimmedTop (12).withTrimmedBottom (26));
    }

private:
    AltitudProcessor& proc;
    theme::LookAndFeel lnf;
    std::unique_ptr<hs::PresetBar> presetBar;
    AltitudDisplay display;
    AltitudPanel panel;
    juce::Rectangle<int> header, panelArea;
};

juce::AudioProcessorEditor* AltitudProcessor::createEditor() { return new AltitudEditor (*this); }

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AltitudProcessor(); }
#endif
