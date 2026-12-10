// ============================================================================
//  Niebla NR, by Hankins Studio
//  Reduccion de ruido (referencias: iZotope RX Spectral/Voice De-noise,
//  Acon DeNoise y DeHum):
//   - Ruido de fondo constante: APRENDER captura la huella del ruido; o modo
//     adaptativo, que la sigue solo (minimos estadisticos por banda).
//   - Resta espectral con umbral, reduccion maxima y suavizado contra el
//     "ruido musical".
//   - Zumbido de 50/60 Hz y sus armonicos con filtros muy estrechos.
//   - Modo Voz: FFT corta (~11 ms) para usarlo mientras se graba o en directo.
//   - Escucha del residuo: lo que se quita.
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
    static const juce::String reduction { "nr_reduction" }, threshold { "nr_threshold" }, smooth { "nr_smooth" }, learn { "nr_learn" },
        adaptive { "nr_adaptive" }, mode { "nr_mode" }, hum { "nr_hum" }, humHarm { "nr_hum_harm" }, humDepth { "nr_hum_depth" }, residual { "nr_residual" };
}
static const juce::Colour kAccent = theme::bandColour (4);

static juce::AudioProcessorValueTreeState::ParameterLayout nieblaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::reduction, 1 }, T ("Reducción"), NormalisableRange<float> (0, 40, 0.01f), 0.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::threshold, 1 }, T ("Umbral"), NormalisableRange<float> (-10, 20, 0.01f), 3.0f, dB));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::smooth, 1 }, T ("Suavizado"), NormalisableRange<float> (0, 100, 0.1f), 50.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::learn, 1 }, T ("Aprender"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::adaptive, 1 }, T ("Adaptativo"), true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, T ("Modo"), StringArray { "Fondo", "Voz" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::hum, 1 }, T ("Zumbido"), StringArray { "Apagado", "50 Hz", "60 Hz" }, 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { ids::humHarm, 1 }, T ("Armónicos del zumbido"), 1, 10, 5));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::humDepth, 1 }, T ("Profundidad del zumbido"), NormalisableRange<float> (0, 40, 0.01f), 30.0f, dB));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::residual, 1 }, T ("Escuchar lo que se quita"), false));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> nieblaPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Reduccion moderada (10-20 dB) con suavizado alto para evitar el sonido "acuatico";
    // zumbido de red a 50 Hz en Europa y 60 Hz en America, con sus armonicos.
    return {
        P ("Instrumento/Voz", "Voz limpia (modo voz)",           { { mode, 1 }, { reduction, 12 }, { threshold, 4 }, { smooth, 55 }, { adaptive, 1 } }),
        P ("Instrumento/Voz", "Podcast en casa",                 { { mode, 1 }, { reduction, 15 }, { threshold, 4 }, { smooth, 60 }, { adaptive, 1 }, { hum, 1 }, { humHarm, 4 } }),
        P ("Instrumento/Voz", "Entrevista en la calle",          { { mode, 1 }, { reduction, 20 }, { threshold, 6 }, { smooth, 60 }, { adaptive, 1 } }),
        P ("Instrumento/Voz", "Voz cantada (suave)",             { { mode, 1 }, { reduction, 8 }, { threshold, 3 }, { smooth, 65 }, { adaptive, 1 } }),
        P ("Instrumento/Diálogo de cine", "Limpieza de diálogo", { { mode, 1 }, { reduction, 10 }, { threshold, 3 }, { smooth, 70 }, { adaptive, 1 } }),
        P ("Instrumento/Diálogo de cine", "Exteriores con viento", { { mode, 1 }, { reduction, 18 }, { threshold, 6 }, { smooth, 65 }, { adaptive, 1 } }),
        P ("Instrumento/Diálogo de cine", "Interior con aire",   { { mode, 1 }, { reduction, 12 }, { threshold, 4 }, { smooth, 70 }, { adaptive, 1 } }),
        P ("Instrumento/Guitarra acústica", "Respetar el aire",  { { reduction, 8 }, { threshold, 2 }, { smooth, 60 }, { adaptive, 1 } }),
        P ("Instrumento/Guitarra acústica", "Micro de previo ruidoso", { { reduction, 14 }, { threshold, 4 }, { smooth, 60 }, { adaptive, 1 } }),
        P ("Instrumento/Guitarra acústica", "Pastilla con zumbido", { { reduction, 10 }, { threshold, 3 }, { smooth, 55 }, { adaptive, 1 }, { hum, 1 }, { humHarm, 6 } }),
        P ("Instrumento/Guitarra eléctrica", "Ruido de amplificador", { { reduction, 14 }, { threshold, 4 }, { smooth, 55 }, { adaptive, 1 }, { hum, 1 }, { humHarm, 8 } }),
        P ("Instrumento/Guitarra eléctrica", "Pastillas de bobina simple", { { hum, 1 }, { humHarm, 10 }, { humDepth, 30 }, { reduction, 8 }, { adaptive, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Distorsión (soplido)", { { reduction, 18 }, { threshold, 5 }, { smooth, 55 }, { adaptive, 1 } }),
        P ("Instrumento/Bajo", "Zumbido de cable",               { { hum, 1 }, { humHarm, 6 }, { humDepth, 30 } }),
        P ("Instrumento/Bajo", "Ruido de previo",                { { reduction, 10 }, { threshold, 3 }, { smooth, 55 }, { adaptive, 1 } }),
        P ("Instrumento/Bajo", "Zumbido y ruido",                { { hum, 1 }, { humHarm, 6 }, { humDepth, 25 }, { reduction, 10 }, { adaptive, 1 } }),
        P ("Tarea/Ruido de fondo", "Suave (aire acondicionado)", { { reduction, 12 }, { threshold, 3 }, { smooth, 50 }, { adaptive, 1 } }),
        P ("Tarea/Ruido de fondo", "Fuerte",                     { { reduction, 24 }, { threshold, 5 }, { smooth, 65 }, { adaptive, 1 } }),
        P ("Tarea/Ruido de fondo", "Soplido de cinta",           { { reduction, 15 }, { threshold, 2 }, { smooth, 70 }, { adaptive, 1 } }),
        P ("Tarea/Ruido de fondo", "Exteriores (cambiante)",     { { reduction, 18 }, { threshold, 6 }, { smooth, 60 }, { adaptive, 1 } }),
        P ("Tarea/Zumbido", "50 Hz (Europa)",                    { { hum, 1 }, { humHarm, 6 }, { humDepth, 30 } }),
        P ("Tarea/Zumbido", "60 Hz (América)",                   { { hum, 2 }, { humHarm, 6 }, { humDepth, 30 } }),
        P ("Tarea/Zumbido", "50 Hz y ruido de fondo",            { { hum, 1 }, { humHarm, 6 }, { humDepth, 30 }, { reduction, 12 }, { adaptive, 1 } }),
    };
}

// ============================================================================
class NieblaProcessor : public hs::PluginBase, private juce::Timer
{
public:
    static constexpr int maxBins = 1025;   // FFT de 2048

    NieblaProcessor() : PluginBase (nieblaLayout(), "Niebla", nieblaPresets(), "Niebla NR")
    {
        for (auto& x : dispIn) x = -120.0f;
        for (auto& x : dispOut) x = -120.0f;
        for (auto& x : dispNoise) x = -120.0f;
        startTimerHz (4);   // guarda en la sesion la huella recien aprendida (en el hilo de mensajes)
    }
    ~NieblaProcessor() override { stopTimer(); }

    void setStateInformation (const void* data, int size) override
    {
        PluginBase::setStateInformation (data, size);
        stageProfileFromState();   // se lee aqui; el audio solo copia los numeros ya preparados
    }

    // el modo (Fondo / Voz) cambia el tamano de la FFT y la latencia: con fundido
    int modeIndex() const { return output.structure (0); }
    void requestStructure() override { output.requestStructure ({ iv (ids::mode), iv (ids::hum) }); }   // modo y zumbido con fundido
    int currentLatency() const override { return modeIndex() == 1 ? 512 : 2048; }

    void prepare (double sr, int, int nCh) override
    {
        for (int m = 0; m < 2; ++m)
            stft[(size_t) m].prepare (m == 0 ? 11 : 9, nCh, [this, m] (std::complex<float>** b, int c, int n) { frame (m, b, c, n); });
        for (auto& st : state) st.init();
        activeMode = modeIndex();
        for (auto& ch : humFilters) for (auto& f : ch) f.reset();
        stageProfileFromState(); applyStagedProfile();
    }

    void resetState() override { for (auto& st : state) st.init(); for (auto& s : stft) s.reset(); applyStagedProfile(); }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        applyStagedProfile();
        const int m = modeIndex();
        if (m != activeMode) { stft[(size_t) m].reset(); state[(size_t) m].init(); activeMode = m; }

        // Zumbido: filtros de muesca en la frecuencia y sus armonicos
        currentFs = fs;
        const int humIdx = output.structure (1);
        if (humIdx > 0 && v (ids::humDepth) > 0.01f)
        {
            const double f0 = humIdx == 1 ? 50.0 : 60.0;
            const int harm = juce::jlimit (1, 10, iv (ids::humHarm));
            if (humIdx != lastHum || harm != lastHarm || std::abs (v (ids::humDepth) - lastDepth) > 0.01f)
            {
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < 10; ++k)
                    {
                        auto& f = humFilters[(size_t) c][(size_t) k];
                        const double fk = f0 * (k + 1);
                        if (k < harm && fk < 0.45 * fs) peaking (f, fk, 18.0 + 4.0 * k, -v (ids::humDepth) * (k == 0 ? 1.0 : 0.85));
                        else f.identity();
                    }
                lastHum = humIdx; lastHarm = harm; lastDepth = v (ids::humDepth);
            }
            for (int c = 0; c < nCh; ++c)
            {
                float* x = buffer.getWritePointer (c);
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                {
                    double y = x[i];
                    for (int k = 0; k < harm; ++k) y = humFilters[(size_t) c][(size_t) k].process (y);
                    x[i] = (float) y;
                }
            }
        }
        else lastHum = 0;

        stft[(size_t) m].process (buffer.getArrayOfWritePointers(), nCh, buffer.getNumSamples());
    }

    // --- Huella aprendida: se guarda con la sesion ---
    // Hilo de mensajes: texto <-> numeros. Hilo de audio: solo copia numeros ya preparados (sin reservar memoria).
    void timerCallback() override
    {
        if (! profileToSave.exchange (false, std::memory_order_acquire)) return;
        juce::StringArray s;
        for (int k = 0; k < maxBins; ++k) s.add (juce::String (sharedProfile[(size_t) k].load (std::memory_order_relaxed), 8));
        apvts.state.setProperty ("noise_profile", s.joinIntoString (","), nullptr);
    }

    void stageProfileFromState()
    {
        const auto str = apvts.state.getProperty ("noise_profile").toString();
        auto parts = juce::StringArray::fromTokens (str, ",", "");
        if (str.isEmpty() || parts.size() != maxBins) { stagedReady.store (2, std::memory_order_release); return; }
        for (int k = 0; k < maxBins; ++k) sharedProfile[(size_t) k].store (parts[k].getFloatValue(), std::memory_order_relaxed);
        stagedReady.store (1, std::memory_order_release);
    }

    void applyStagedProfile()
    {
        const int st = stagedReady.exchange (0, std::memory_order_acquire);
        if (st == 1) { for (int k = 0; k < maxBins; ++k) learned[(size_t) k] = sharedProfile[(size_t) k].load (std::memory_order_relaxed); hasProfile = true; }
        else if (st == 2) hasProfile = false;
    }

    std::array<std::atomic<float>, maxBins> dispIn {}, dispOut {}, dispNoise {};
    std::atomic<int> dispBins { 1025 };
    std::atomic<bool> hasProfileAtomic { false };
    std::atomic<float> learnedSeconds { 0 };

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Niebla NR"; }

private:
    struct ModeState
    {
        std::vector<float> smoothPow, minNow, minPrev, gainPrev, accum;
        int frames = 0, accumFrames = 0;
        void init()
        {
            smoothPow.assign (maxBins, 0.0f); minNow.assign (maxBins, 1e10f); minPrev.assign (maxBins, 1e10f);
            gainPrev.assign (maxBins, 1.0f); accum.assign (maxBins, 0.0f); frames = 0; accumFrames = 0;
        }
    };

    // Filtro de pico (RBJ) para las muescas del zumbido
    static void peaking (dyn::Biquad& f, double fc, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double ww = 2 * juce::MathConstants<double>::pi * fc / currentFs, al = std::sin (ww) / (2 * q), cw = std::cos (ww);
        const double a0 = 1 + al / A;
        f.b0 = (1 + al * A) / a0; f.b1 = -2 * cw / a0; f.b2 = (1 - al * A) / a0; f.a1 = -2 * cw / a0; f.a2 = (1 - al / A) / a0;
    }
    static inline double currentFs = 48000.0;

    void frame (int m, std::complex<float>** bins, int nCh, int numBins)
    {
        currentFs = fs;
        auto& st = state[(size_t) m];
        const float floorG = (float) dyn::dbToGain (-v (ids::reduction));
        const float thr = (float) std::pow (10.0, v (ids::threshold) / 10.0);   // umbral en potencia
        const float sm = v (ids::smooth) / 100.0f;
        const bool adaptive = bv (ids::adaptive), learning = bv (ids::learn), residual = bv (ids::residual);
        const int binsHere = numBins;
        // Escala para comparar entre tamanos de FFT: potencia por bin normalizada
        const float scale = 1.0f / (float) ((numBins - 1) * 2);
        const int ratio = (maxBins - 1) / (numBins - 1);   // 1 (2048) o 4 (512)

        // Potencia media de los canales
        std::array<float, maxBins> pw {};
        for (int k = 0; k < binsHere; ++k)
        {
            float p = 0;
            for (int c = 0; c < nCh; ++c) p += std::norm (bins[c][k]);
            pw[(size_t) k] = p / nCh * scale * scale;
        }

        // Seguimiento adaptativo: minimo del espectro suavizado en ventanas de ~1,5 s
        const int framesPerWindow = juce::jmax (8, (int) (1.5 * fs / (numBins - 1) / 0.5));
        for (int k = 0; k < binsHere; ++k)
        {
            // los primeros cuadros (arranque de la FFT, todavia con ceros) no cuentan
            st.smoothPow[(size_t) k] = st.frames <= 6 ? pw[(size_t) k] : 0.92f * st.smoothPow[(size_t) k] + 0.08f * pw[(size_t) k];
            if (st.frames > 10) st.minNow[(size_t) k] = std::min (st.minNow[(size_t) k], st.smoothPow[(size_t) k]);
        }
        if (++st.frames % framesPerWindow == 0)
        {
            st.minPrev = st.minNow;
            std::fill (st.minNow.begin(), st.minNow.end(), 1e10f);
        }

        // Aprender: media de la potencia mientras esta pulsado (en la escala de la FFT larga)
        if (learning)
        {
            for (int k = 0; k < maxBins; ++k) st.accum[(size_t) k] += pw[(size_t) juce::jmin (binsHere - 1, k / ratio)];
            ++st.accumFrames;
            learnedSeconds = (float) (st.accumFrames * (numBins - 1) * 0.5 / fs);
            wasLearning = true;
        }
        else if (wasLearning)
        {
            if (st.accumFrames > 0)
            {
                for (int k = 0; k < maxBins; ++k) learned[(size_t) k] = st.accum[(size_t) k] / (float) st.accumFrames;
                hasProfile = true;
                for (int k = 0; k < maxBins; ++k) sharedProfile[(size_t) k].store (learned[(size_t) k], std::memory_order_relaxed);
                profileToSave.store (true, std::memory_order_release);
            }
            std::fill (st.accum.begin(), st.accum.end(), 0.0f);
            st.accumFrames = 0;
            wasLearning = false;
        }
        hasProfileAtomic = hasProfile;

        // Estimacion adaptativa: minimo por bin y, para no confundir notas
        // sostenidas con ruido, mediana con los bins vecinos (un tono ocupa
        // 3-4 bins; el ruido de fondo cambia despacio con la frecuencia)
        std::array<float, maxBins> rawN {}, adaptN {};
        if (! hasProfile || adaptive)
        {
            for (int k = 0; k < binsHere; ++k)
            {
                const float mp = std::min (st.minNow[(size_t) k], st.minPrev[(size_t) k]);
                rawN[(size_t) k] = (mp > 1e9f ? st.smoothPow[(size_t) k] : mp) * 2.0f;   // sesgo del minimo
            }
            const int half = juce::jmax (3, 6 / ratio + 2);
            std::array<float, 32> tmp {};
            for (int k = 0; k < binsHere; ++k)
            {
                const int a = juce::jmax (0, k - half), b = juce::jmin (binsHere - 1, k + half);
                int m = 0; for (int q = a; q <= b; ++q) tmp[(size_t) m++] = rawN[(size_t) q];
                std::nth_element (tmp.begin(), tmp.begin() + m / 2, tmp.begin() + m);
                adaptN[(size_t) k] = std::min (rawN[(size_t) k], tmp[(size_t) (m / 2)]);
            }
        }

        // Ganancia por bin (resta espectral con suelo)
        std::array<float, maxBins> g {};
        for (int k = 0; k < binsHere; ++k)
        {
            float noise;
            if (hasProfile && ! adaptive) noise = learned[(size_t) juce::jmin (maxBins - 1, k * ratio)];
            else
            {
                noise = adaptN[(size_t) k];
                if (hasProfile) noise = std::max (noise, learned[(size_t) juce::jmin (maxBins - 1, k * ratio)]);
            }
            const float p = pw[(size_t) k] + 1e-20f;
            float gain = 1.0f;
            if (floorG < 0.9999f)
            {
                const float rem = 1.0f - thr * noise / p;
                gain = juce::jlimit (floorG, 1.0f, rem);
            }
            // Suavizado temporal: sube rapido, baja segun el suavizado
            const float prev = st.gainPrev[(size_t) k];
            gain = gain > prev ? prev + (gain - prev) * (0.9f - 0.5f * sm) : prev + (gain - prev) * (1.0f - 0.75f * sm);
            g[(size_t) k] = gain;
            dispNoise[(size_t) juce::jmin (maxBins - 1, k * ratio)] = 10.0f * std::log10 (noise + 1e-20f);
        }
       #ifdef NB_DEBUG
        if (st.frames % 40 == 0) { double sn = 0, sp = 0, sg = 0; for (int k = 10; k < 900; ++k) { sp += pw[(size_t) k]; sg += g[(size_t) k]; sn += std::min (st.minNow[(size_t) k], st.minPrev[(size_t) k]); }
            std::fprintf (stderr, "frame %d pw %.3g min %.3g gmean %.3f floor %.3f\n", st.frames, sp / 890, sn / 890, sg / 890, floorG); }
       #endif
        // Suavizado en frecuencia
        if (sm > 0.01f)
            for (int k = 1; k < binsHere - 1; ++k)
                g[(size_t) k] = (1.0f - 0.5f * sm) * g[(size_t) k] + 0.25f * sm * (g[(size_t) (k - 1)] + g[(size_t) (k + 1)]);
        for (int k = 0; k < binsHere; ++k) st.gainPrev[(size_t) k] = g[(size_t) k];

        for (int c = 0; c < nCh; ++c)
            for (int k = 0; k < binsHere; ++k)
                bins[c][k] *= residual ? (1.0f - g[(size_t) k]) : g[(size_t) k];

        // Datos para la pantalla
        for (int k = 0; k < binsHere; ++k)
        {
            const float in = 10.0f * std::log10 (pw[(size_t) k] + 1e-20f);
            const float out = in + 20.0f * std::log10 (g[(size_t) k] + 1e-6f);
            for (int r = 0; r < ratio && k * ratio + r < maxBins; ++r)
            {
                dispIn[(size_t) (k * ratio + r)] = in;
                dispOut[(size_t) (k * ratio + r)] = out;
                if (r > 0) dispNoise[(size_t) (k * ratio + r)] = dispNoise[(size_t) (k * ratio)].load();
            }
        }
    }

    std::array<spec::Stft, 2> stft;
    std::array<ModeState, 2> state;
    std::array<std::array<dyn::Biquad, 10>, 2> humFilters;
    std::array<float, maxBins> learned {};
    bool hasProfile = false, wasLearning = false;
    std::array<std::atomic<float>, maxBins> sharedProfile {};
    std::atomic<bool> profileToSave { false };
    std::atomic<int> stagedReady { 0 };   // 1: huella nueva lista, 2: la sesion no tiene huella
    int activeMode = 0, lastHum = 0, lastHarm = 0;
    float lastDepth = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NieblaProcessor)
};

// ============================================================================
class NieblaDisplay : public juce::Component, private juce::Timer
{
public:
    explicit NieblaDisplay (NieblaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (25); }
    ~NieblaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f));
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("ESPECTRO · EL RUIDO ES LA NIEBLA: SE ACLARA CON LA REDUCCIÓN"), title, juce::Justification::centredLeft);
        {
            auto lg = title.withTrimmedRight (30);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (kAccent); g.drawText (T ("■ SALIDA"), lg.removeFromRight (80), juce::Justification::centredRight);
            g.setColour (theme::bandColour (2)); g.drawText (T ("— RUIDO (NIEBLA)"), lg.removeFromRight (120), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.7f)); g.drawText (T ("— ENTRADA"), lg.removeFromRight (90), juce::Justification::centredRight);
        }
        a.removeFromTop (4);
        auto plot = a.withTrimmedRight (30).withTrimmedBottom (14);
        const double fs = proc.fs;
        auto x = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        auto yy = [&] (float db) { return plot.getY() + juce::jlimit (0.0f, 1.0f, (-10.0f - db) / 110.0f) * plot.getHeight(); };
        g.setFont (theme::font (9.5f, 600));
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawVerticalLine ((int) x (f), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x (f) - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        auto curve = [&] (const std::array<std::atomic<float>, NieblaProcessor::maxBins>& arr, bool smoothIt)
        {
            juce::Path p; bool started = false;
            for (float px = plot.getX(); px <= plot.getRight(); px += 2.0f)
            {
                const double f = 20.0 * std::pow (1000.0, (px - plot.getX()) / plot.getWidth());
                const int bin = juce::jlimit (1, NieblaProcessor::maxBins - 1, (int) (f * 2048.0 / fs));
                float v = arr[(size_t) bin].load();
                if (smoothIt) { const int b2 = juce::jmin (NieblaProcessor::maxBins - 1, (int) (bin * 1.06) + 1); for (int b = bin; b <= b2; ++b) v = std::max (v, arr[(size_t) b].load()); }
                const float py = yy (v + 3.0f * (float) std::log2 (f / 1000.0));
                if (! started) { p.startNewSubPath (px, py); started = true; } else p.lineTo (px, py);
            }
            return p;
        };
        auto pin = curve (proc.dispIn, true), pout = curve (proc.dispOut, true), pn = curve (proc.dispNoise, true);
        juce::Path fill (pout); fill.lineTo (plot.getRight(), plot.getBottom()); fill.lineTo (plot.getX(), plot.getBottom()); fill.closeSubPath();
        g.setColour (kAccent.withAlpha (0.35f)); g.fillPath (fill);

        // NIEBLA: el ruido es un banco de niebla bajo su curva. Cuanta mas
        // reduccion, mas se aclara y mas asoma la senal util por encima.
        {
            const float red = proc.v (ids::reduction);
            const float density = 0.08f + 0.42f * (1.0f - juce::jlimit (0.0f, 1.0f, red / 30.0f));
            juce::Path under (pn); under.lineTo (plot.getRight(), plot.getBottom()); under.lineTo (plot.getX(), plot.getBottom()); under.closeSubPath();
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (under);
            for (int layer = 0; layer < 4; ++layer)
            {
                // jirones que se desplazan despacio, cada capa a su ritmo
                juce::Path wisp;
                const float depth = plot.getHeight() * (0.04f + 0.07f * layer);
                const float sp = (float) fogT * (8.0f + 5.0f * layer) * (layer % 2 ? -1.0f : 1.0f);
                bool st = false;
                for (float px = plot.getX(); px <= plot.getRight(); px += 4.0f)
                {
                    const double f = 20.0 * std::pow (1000.0, (px - plot.getX()) / plot.getWidth());
                    const int bin = juce::jlimit (1, NieblaProcessor::maxBins - 1, (int) (f * 2048.0 / fs));
                    const float ny = yy (proc.dispNoise[(size_t) bin].load() + 3.0f * (float) std::log2 (f / 1000.0));
                    const float wob = 6.0f * std::sin ((px + sp) * 0.013f + layer * 1.7f) + 4.0f * std::sin ((px - sp * 0.6f) * 0.031f + layer);
                    const float py = ny + depth + wob;
                    if (! st) { wisp.startNewSubPath (px, py); st = true; } else wisp.lineTo (px, py);
                }
                wisp.lineTo (plot.getRight(), plot.getBottom()); wisp.lineTo (plot.getX(), plot.getBottom()); wisp.closeSubPath();
                g.setColour (juce::Colours::white.withAlpha (density * (0.32f - 0.05f * layer)));
                g.fillPath (wisp);
            }
            // borde superior de la niebla, difuso
            g.setColour (juce::Colours::white.withAlpha (density * 0.35f));
            g.strokePath (pn, juce::PathStrokeType (6.0f));
        }
        // zumbido: columnas finas en sus armonicos
        if (proc.iv (ids::hum) > 0)
        {
            const double base = proc.iv (ids::hum) == 1 ? 50.0 : 60.0;
            for (int h = 1; h <= proc.iv (ids::humHarm); ++h)
            {
                const float xx = x (base * h);
                g.setColour (theme::bandColour (0).withAlpha (0.18f)); g.fillRect (xx - 3, plot.getY(), 6.0f, plot.getHeight());
                g.setColour (theme::bandColour (0).withAlpha (0.8f)); g.drawVerticalLine ((int) xx, plot.getY(), plot.getBottom());
            }
        }
        g.setColour (theme::paper.withAlpha (0.55f)); g.strokePath (pin, juce::PathStrokeType (1.0f));
        g.setColour (kAccent); g.strokePath (pout, juce::PathStrokeType (1.4f));
        g.setColour (theme::bandColour (2)); g.strokePath (pn, juce::PathStrokeType (1.6f));

        g.setFont (theme::font (10.0f, 700, 0.12f));
        g.setColour (theme::paper.withAlpha (0.85f));
        juce::String state = proc.bv (ids::learn) ? T ("APRENDIENDO EL RUIDO · ") + juce::String (proc.learnedSeconds.load(), 1).replaceCharacter ('.', ',') + " s"
                           : proc.bv (ids::adaptive) ? T ("MODO ADAPTATIVO: SIGUE EL RUIDO SOLO")
                           : proc.hasProfileAtomic.load() ? T ("USANDO LA HUELLA APRENDIDA") : T ("SIN HUELLA: PULSA APRENDER O ACTIVA EL MODO ADAPTATIVO");
        g.drawText (state, plot.reduced (8, 6).removeFromTop (16), juce::Justification::centredLeft);
    }

private:
    double fogT = 0.0;
    void timerCallback() override { fogT += 1.0 / 25.0; repaint(); }
    NieblaProcessor& proc;
    juce::Image plane;
};

class NieblaPanel : public vintage::ModePanel
{
public:
    explicit NieblaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        red = knob (ids::reduction, T ("REDUCCIÓN"), kAccent, T ("Cuánto se puede bajar el ruido como máximo. A 0 no hace nada"));
        thr = knob (ids::threshold, T ("UMBRAL"), kAccent, T ("Cuánto por encima del ruido tiene que estar algo para respetarlo. Más alto: quita más, pero toca más la señal"));
        sm = knob (ids::smooth, T ("SUAVIZADO"), kAccent, T ("Evita el 'ruido musical' (pitidos metálicos) a cambio de algo de definición"));
        learn = toggle (ids::learn, T ("APRENDER"), theme::bandColour (2), T ("Púlsalo mientras suena solo ruido (un segundo o más) y suéltalo: queda guardada la huella"));
        adapt = toggle (ids::adaptive, T ("ADAPTATIVO"), kAccent, T ("Sigue el ruido solo, aunque cambie. Desactívalo para usar solo la huella aprendida"));
        mode = combo (ids::mode, T ("MODO"), T ("Fondo: máxima calidad (43 ms de latencia). Voz: casi sin latencia, para grabar o en directo"));
        mode->box->setItems ({ "Fondo", "Voz" });
        hum = combo (ids::hum, T ("ZUMBIDO"), T ("Frecuencia de la red: 50 Hz en Europa, 60 Hz en América"));
        hum->box->setItems ({ "Apagado", "50 Hz", "60 Hz" });
        harm = knob (ids::humHarm, T ("ARMÓNICOS"), theme::bandColour (0), T ("Cuántos armónicos del zumbido se quitan"));
        depth = knob (ids::humDepth, T ("PROFUNDIDAD"), theme::bandColour (0), T ("Cuánto se bajan las frecuencias del zumbido"));
        res = toggle (ids::residual, T ("ESCUCHAR LO QUE SE QUITA"), theme::fg(), T ("Si oyes voz o instrumento aquí, estás quitando de más"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("RUIDO DE FONDO"), kAccent);
        ui::paintGroup (g, g2, T ("HUELLA Y MODO"), theme::bandColour (2));
        ui::paintGroup (g, g3, T ("ZUMBIDO"), theme::bandColour (0));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.38f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.27f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (10); const int w = r.getWidth() / 3; place (r.removeFromLeft (w), red); place (r.removeFromLeft (w), thr); place (r, sm); }
        { auto r = g2.reduced (12, 14).withTrimmedTop (4);
          place (r.removeFromTop (48), mode); r.removeFromTop (10);
          learn->button.setBounds (r.removeFromTop (28)); r.removeFromTop (8);
          adapt->button.setBounds (r.removeFromTop (28)); r.removeFromTop (8);
          res->button.setBounds (r.removeFromTop (28)); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (4); place (r.removeFromTop (48), hum); r.removeFromTop (6);
          const int w = r.getWidth() / 2; place (r.removeFromLeft (w), harm); place (r, depth); }
    }
private:
    Knob* red {}, * thr {}, * sm {}, * harm {}, * depth {}; Toggle* learn {}, * adapt {}, * res {}; Combo* mode {}, * hum {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* NieblaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "NIEBLA NR",
        [this] { return T ("LATENCIA ") + heq::theme::num (1000.0 * currentLatency() / fs, 1) + " ms"; },
        std::make_unique<NieblaDisplay> (*this), std::make_unique<NieblaPanel> (apvts), 1080, 700, 270);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NieblaProcessor(); }
#endif
