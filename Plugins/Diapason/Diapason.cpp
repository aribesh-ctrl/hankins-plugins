// ============================================================================
//  Tuning, by Hankins Studio
//  Afinador cromático (referencias: Peterson StroboSoft, TC Polytune, el
//  afinador de Logic):
//   - Detección de tono YIN sobre la señal (de 30 Hz a 1,5 kHz: del bajo de
//     cinco cuerdas a la voz y los vientos), con interpolación fina.
//   - La nota, su octava y la desviación en cents, con aguja y estroboscopio.
//   - Referencia de La de 415 a 466 Hz, notación latina o anglosajona e
//     instrumentos transpositores (Si bemol, Mi bemol, Fa).
//   - Silenciar la salida mientras se afina (como un afinador de pedal).
//   - No toca el audio. El análisis se hace en la interfaz: no gasta CPU de
//     audio.
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String ref { "tu_ref" }, notation { "tu_notation" }, transpose { "tu_transpose" }, mute { "tu_mute" }, view { "tu_view" },
        strings { "tu_strings" };
}

// ============================================================================
//  Afinaciones por instrumento (de la cuerda mas grave a la mas aguda, en
//  notacion cientifica: La4 = 440 Hz). En los instrumentos de ordenes dobles
//  se listan las notas distintas que suenan.
// ============================================================================
namespace tunings
{
struct Def { const char* group; const char* name; const char* notes; };
inline const std::vector<Def>& all()
{
    static const std::vector<Def> t {
        { "",               "Cromático (cualquier nota)", "" },
        { "Guitarra",       "Estándar (Mi La Re Sol Si Mi)", "E2 A2 D3 G3 B3 E4" },
        { "Guitarra",       "Drop D",                     "D2 A2 D3 G3 B3 E4" },
        { "Guitarra",       "Drop C",                     "C2 G2 C3 F3 A3 D4" },
        { "Guitarra",       "Drop B",                     "B1 F#2 B2 E3 G#3 C#4" },
        { "Guitarra",       "Medio tono abajo (Mi bemol)", "D#2 G#2 C#3 F#3 A#3 D#4" },
        { "Guitarra",       "Un tono abajo (Re estándar)", "D2 G2 C3 F3 A3 D4" },
        { "Guitarra",       "Afinación en B (barítono)",  "B1 E2 A2 D3 F#3 B3" },
        { "Guitarra",       "Nashville",                  "E3 A3 D4 G4 B3 E4" },
        { "Guitarra",       "Abierta de Sol (Open G)",    "D2 G2 D3 G3 B3 D4" },
        { "Guitarra",       "Abierta de Re (Open D)",     "D2 A2 D3 F#3 A3 D4" },
        { "Guitarra",       "Abierta de Mi (Open E)",     "E2 B2 E3 G#3 B3 E4" },
        { "Guitarra",       "Abierta de La (Open A)",     "E2 A2 E3 A3 C#4 E4" },
        { "Guitarra",       "Abierta de Do (Open C)",     "C2 G2 C3 G3 C4 E4" },
        { "Guitarra",       "Re menor abierta (Open Dm)", "D2 A2 D3 F3 A3 D4" },
        { "Guitarra",       "DADGAD",                     "D2 A2 D3 G3 A3 D4" },
        { "Guitarra",       "7 cuerdas",                  "B1 E2 A2 D3 G3 B3 E4" },
        { "Guitarra",       "8 cuerdas",                  "F#1 B1 E2 A2 D3 G3 B3 E4" },
        { "Guitarra",       "12 cuerdas (órdenes en octava)", "E2 E3 A2 A3 D3 D4 G3 G4 B3 E4" },
        { "Bajo",           "4 cuerdas",                  "E1 A1 D2 G2" },
        { "Bajo",           "5 cuerdas",                  "B0 E1 A1 D2 G2" },
        { "Bajo",           "6 cuerdas",                  "B0 E1 A1 D2 G2 C3" },
        { "Bajo",           "Drop D",                     "D1 A1 D2 G2" },
        { "Bajo",           "Medio tono abajo",           "D#1 G#1 C#2 F#2" },
        { "Bajo",           "Fender Bass VI",             "E1 A1 D2 G2 B2 E3" },
        { "Ukelele",        "Soprano, concierto y tenor (Sol Do Mi La)", "G4 C4 E4 A4" },
        { "Ukelele",        "Tenor con Sol grave",        "G3 C4 E4 A4" },
        { "Ukelele",        "Barítono",                   "D3 G3 B3 E4" },
        { "Ukelele",        "Re (Re Sol Si Mi, clásica)", "A4 D4 F#4 B4" },
        { "Guitalele",      "Guitalele",                  "A2 D3 G3 C4 E4 A4" },
        { "Charango",       "Charango (Sol Do Mi La Mi)", "G4 C5 E4 E5 A4" },
        { "Mandolina",      "Mandolina (Sol Re La Mi)",   "G3 D4 A4 E5" },
        { "Mandolina",      "Mandola",                    "C3 G3 D4 A4" },
        { "Bandurria y laúd", "Bandurria",                "G#3 C#4 F#4 B4 E5 A5" },
        { "Bandurria y laúd", "Laúd español",             "G#2 C#3 F#3 B3 E4 A4" },
        { "Banjo",          "5 cuerdas (Sol abierta)",    "G4 D3 G3 B3 D4" },
        { "Banjo",          "5 cuerdas Double C",         "G4 C3 G3 C4 D4" },
        { "Banjo",          "Tenor (Do Sol Re La)",       "C3 G3 D4 A4" },
        { "Banjo",          "Tenor irlandés (Sol Re La Mi)", "G2 D3 A3 E4" },
        { "Otras cuerdas",  "Timple canario",             "G4 C5 E4 A4 D5" },
        { "Otras cuerdas",  "Cuatro venezolano",          "A3 D4 F#4 B3" },
        { "Otras cuerdas",  "Cavaquinho",                 "D4 G4 B4 D5" },
        { "Otras cuerdas",  "Bouzouki irlandés",          "G2 D3 A3 D4" },
        { "Otras cuerdas",  "Requinto",                   "A2 D3 G3 C4 E4 A4" },
        { "Arco",           "Violín",                     "G3 D4 A4 E5" },
        { "Arco",           "Viola",                      "C3 G3 D4 A4" },
        { "Arco",           "Violonchelo",                "C2 G2 D3 A3" },
        { "Arco",           "Contrabajo",                 "E1 A1 D2 G2" },
    };
    return t;
}
// "C#3" -> 49 (Do4 = 60)
inline int midiOf (const juce::String& n)
{
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int digitAt = n.indexOfAnyOf ("0123456789");
    if (digitAt <= 0) return -1;
    const auto pcs = n.substring (0, digitAt);
    for (int pc = 0; pc < 12; ++pc) if (pcs == names[pc]) return (n.substring (digitAt).getIntValue() + 1) * 12 + pc;
    return -1;
}
inline std::vector<int> notesOf (int index)
{
    std::vector<int> v;
    const auto& t = all();
    if (index <= 0 || index >= (int) t.size()) return v;
    for (auto& tok : juce::StringArray::fromTokens (t[(size_t) index].notes, " ", "")) if (tok.isNotEmpty()) v.push_back (midiOf (tok));
    return v;
}
} // namespace tunings
static const juce::Colour kAccent = theme::bandColour (3);

static juce::AudioProcessorValueTreeState::ParameterLayout diapasonLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::ref, 1 }, T ("Referencia (La)"), NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " Hz"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::notation, 1 }, T ("Notación"), StringArray { "Do Re Mi", "C D E" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::transpose, 1 }, T ("Instrumento"), StringArray { "En Do (concierto)", T ("En Si bemol"), T ("En Mi bemol"), "En Fa" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::mute, 1 }, T ("Silenciar al afinar"), false));
    // "Horizonte" se añade al final para que las sesiones guardadas con Aguja o Estroboscopio no cambien
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::view, 1 }, T ("Vista"), StringArray { "Aguja", T ("Estroboscopio"), "Horizonte" }, 2));
    {
        StringArray names;
        for (auto& d : tunings::all()) names.add (juce::String (d.group).isEmpty() ? T (d.name) : T (d.group) + " · " + T (d.name));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::strings, 1 }, T ("Afinación de cuerdas"), names, 0));
    }
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> diapasonPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    std::vector<hs::Preset> out {
        // Referencias de La: 440 Hz (ISO 16), 442-443 Hz en orquestas europeas, 415 Hz en barroco.
        // Las afinaciones de cuerda (guitarra, bajo, ukelele, arco...) se añaden abajo, una por afinación.
        P ("Instrumento/Metales", "Trompeta, clarinete, saxo tenor (Si bemol)", { { transpose, 1 } }),
        P ("Instrumento/Metales", "Saxo alto y barítono (Mi bemol)", { { transpose, 2 } }),
        P ("Instrumento/Metales", "Trompa (Fa)",                { { transpose, 3 } }),
        P ("Instrumento/Metales", "Trombón y tuba (en Do)",     { { transpose, 0 } }),
        P ("Instrumento/Voz", "Afinación de voz (aguja)",       { { ref, 440 }, { view, 0 } }),
        P ("Instrumento/Voz", "Horizonte (clase)",              { { ref, 440 }, { view, 2 } }),
        P ("Instrumento/Voz", "Coro a 442 Hz",                  { { ref, 442 }, { view, 0 } }),
        P ("Instrumento/Guitarra", "Ajuste fino (estroboscopio)", { { ref, 440 }, { view, 1 }, { notation, 1 }, { strings, 1 } }),
        P ("Tarea/Referencia", "La 440 Hz (estándar)",          { { ref, 440 } }),
        P ("Tarea/Referencia", "La 442 Hz (orquesta europea)",  { { ref, 442 } }),
        P ("Tarea/Referencia", "La 443 Hz (orquesta alemana)",  { { ref, 443 } }),
        P ("Tarea/Referencia", "La 432 Hz",                     { { ref, 432 } }),
        P ("Tarea/Referencia", "La 415 Hz (barroco)",           { { ref, 415 } }),
        P ("Tarea/Directo", "Afinar en silencio",               { { ref, 440 }, { mute, 1 } }),
        P ("Tarea/Directo", "Notación C D E",                   { { ref, 440 }, { notation, 1 } }),
        P ("Tarea/Directo", "Orquesta (442, estroboscopio)",    { { ref, 442 }, { view, 1 } }),
    };
    // una por afinación de cuerdas, agrupadas por instrumento
    const auto& t = tunings::all();
    for (int i = 1; i < (int) t.size(); ++i)
        out.push_back (hs::Preset { T ("Instrumento/") + T (t[(size_t) i].group), T (t[(size_t) i].name), { { strings, (float) i }, { notation, 0 } } });
    return out;
}

// ============================================================================
namespace tuner
{
// YIN (de Cheveigné y Kawahara, 2002) con interpolación parabólica
inline float yin (const float* x, int n, double fs, float minF, float maxF, float& clarity)
{
    const int tauMin = juce::jmax (2, (int) (fs / maxF)), tauMax = juce::jmin (n / 2, (int) (fs / minF));
    clarity = 0;
    if (tauMax <= tauMin + 2) return 0;
    std::vector<float> d ((size_t) tauMax + 2, 0.0f);
    const int w = n - tauMax;
    for (int tau = 1; tau <= tauMax + 1; ++tau)
    {
        double s = 0;
        for (int i = 0; i < w; ++i) { const double e = x[i] - x[i + tau]; s += e * e; }
        d[(size_t) tau] = (float) s;
    }
    // diferencia normalizada acumulada
    double run = 0; d[0] = 1.0f;
    for (int tau = 1; tau <= tauMax + 1; ++tau) { run += d[(size_t) tau]; d[(size_t) tau] = run > 0 ? (float) (d[(size_t) tau] * tau / run) : 1.0f; }
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau)
        if (d[(size_t) tau] < 0.15f) { while (tau + 1 <= tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau; best = tau; break; }
    if (best < 0)
    {
        float m = 1e9f; for (int tau = tauMin; tau <= tauMax; ++tau) if (d[(size_t) tau] < m) { m = d[(size_t) tau]; best = tau; }
        if (m > 0.35f) return 0;
    }
    const float a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
    const float den = a - 2 * b + c;
    const float shift = std::abs (den) > 1e-9f ? 0.5f * (a - c) / den : 0.0f;
    clarity = juce::jlimit (0.0f, 1.0f, 1.0f - b);
    return (float) (fs / (best + juce::jlimit (-0.5f, 0.5f, shift)));
}

struct Reading { float hz = 0, cents = 0, clarity = 0; int midi = -1; };

inline Reading analyse (const float* x, int n, double fs, double refA, int transposeSemis)
{
    Reading r;
    double e = 0; for (int i = 0; i < n; ++i) e += (double) x[i] * x[i];
    if (10.0 * std::log10 (e / n + 1e-20) < -60.0) return r;   // demasiado bajo
    // Decimar x4 (media de 4) para que YIN sea barato; sirve hasta ~1,5 kHz
    const int f = 4, m = n / f;
    std::vector<float> dsm ((size_t) m);
    for (int i = 0; i < m; ++i) { float s = 0; for (int k = 0; k < f; ++k) s += x[i * f + k]; dsm[(size_t) i] = s / f; }
    float clar = 0;
    const float hz = yin (dsm.data(), m, fs / f, 28.0f, 1500.0f, clar);
    if (hz <= 0) return r;
    // Afinado fino a resolucion completa alrededor del periodo encontrado
    double best = fs / hz;
    {
        const int t0 = (int) std::lround (fs / hz), lo = juce::jmax (2, t0 - 6), hiT = juce::jmin (n / 2, t0 + 6);
        const int w = n - hiT - 1;
        std::array<double, 16> d {};
        int bi = -1; double bv = 1e300;
        for (int tau = lo; tau <= hiT && tau - lo < 16; ++tau)
        {
            double s = 0; for (int i = 0; i < w; ++i) { const double e = x[i] - x[i + tau]; s += e * e; }
            d[(size_t) (tau - lo)] = s; if (s < bv) { bv = s; bi = tau; }
        }
        if (bi > lo && bi < hiT)
        {
            const double a = d[(size_t) (bi - lo - 1)], b = d[(size_t) (bi - lo)], c = d[(size_t) (bi - lo + 1)], den = a - 2 * b + c;
            best = bi + (std::abs (den) > 1e-20 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0);
        }
    }
    const float hzFine = (float) (fs / best);
    r.hz = hzFine; r.clarity = clar;
    const double note = 69.0 + 12.0 * std::log2 (hzFine / refA) + transposeSemis;
    r.midi = (int) std::lround (note);
    r.cents = (float) ((note - r.midi) * 100.0);
    return r;
}

inline juce::String noteName (int midi, bool latin)
{
    static const char* la[] { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    static const char* en[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((midi % 12) + 12) % 12;
    return juce::String (latin ? la[pc] : en[pc]);
}
inline int octaveOf (int midi) { return midi / 12 - 1; }
inline int transposeSemis (int choice) { return choice == 1 ? 2 : choice == 2 ? 9 : choice == 3 ? 7 : 0; }   // sonido real -> nota escrita
} // namespace tuner

class DiapasonProcessor : public hs::PluginBase
{
public:
    static constexpr int kRing = 16384;
    DiapasonProcessor() : PluginBase (diapasonLayout(), "Diapason", diapasonPresets(), juce::String::fromUTF8 ("Tuning")) {}

    void prepare (double, int, int) override { for (auto& x : ring) x.store (0.0f, std::memory_order_relaxed); write = 0; }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        int w = write.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            float s = 0; for (int c = 0; c < nCh; ++c) s += buffer.getSample (c, i);
            ring[(size_t) w].store (s / (float) nCh, std::memory_order_relaxed);   // la interfaz lo lee a la vez: atomico
            w = (w + 1) & (kRing - 1);
        }
        write.store (w, std::memory_order_release);
        if (bv (ids::mute)) { muteGain = std::max (0.0f, muteGain - n / (0.02f * (float) fs)); }
        else muteGain = std::min (1.0f, muteGain + n / (0.02f * (float) fs));
        // tambien el ultimo tramo de vuelta a 1 va en rampa (antes saltaba de golpe al final)
        if (muteGain < 1.0f || lastMute < 1.0f) buffer.applyGainRamp (0, n, lastMute, muteGain);
        lastMute = muteGain;
    }

    // Copia las ultimas n muestras (lo llama la interfaz)
    void latest (float* dst, int n) const
    {
        const int w = write.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) dst[i] = ring[(size_t) ((w - n + i + kRing) & (kRing - 1))].load (std::memory_order_relaxed);
    }

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return juce::String::fromUTF8 ("Tuning"); }

private:
    std::array<std::atomic<float>, kRing> ring {};
    std::atomic<int> write { 0 };
    float muteGain = 1.0f, lastMute = 1.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DiapasonProcessor)
};

// ============================================================================
class DiapasonDisplay : public juce::Component, private juce::Timer
{
public:
    explicit DiapasonDisplay (DiapasonProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); buf.resize (4096); startTimerHz (30); }
    ~DiapasonDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (14, 12);
        const bool latin = proc.iv (ids::notation) == 0;
        const bool active = shown.midi >= 0 && sinceSeen < 20;
        const float cents = smoothCents;
        const bool inTune = active && std::abs (cents) < 3.0f;
        const auto col = inTune ? theme::bandColour (3) : (std::abs (cents) < 15 ? theme::bandColour (2) : theme::bandColour (0));

        // Nota grande
        auto top = a.removeFromTop (a.getHeight() * 0.58f);
        auto noteBox = top.removeFromLeft (top.getWidth() * 0.34f);
        g.setColour (active ? theme::paper : theme::paper.withAlpha (0.25f));
        g.setFont (theme::font (noteBox.getHeight() * 0.62f, 700));
        g.drawText (active ? tuner::noteName (shown.midi, latin) : juce::String ("—"), noteBox.withTrimmedBottom (noteBox.getHeight() * 0.18f), juce::Justification::centred);
        g.setFont (theme::font (16.0f, 600, 0.1f)); g.setColour (theme::paper.withAlpha (0.7f));
        g.drawText (active ? ((targetString >= 0 ? T ("CUERDA ") + juce::String ((int) stringNotes.size() - targetString) : T ("OCTAVA ") + juce::String (tuner::octaveOf (shown.midi)))
                              + "   ·   " + heq::theme::num (shown.hz, 2) + " Hz") : (stringNotes.empty() ? T ("TOCA UNA NOTA") : T ("TOCA UNA CUERDA")),
                    noteBox.removeFromBottom (noteBox.getHeight() * 0.2f), juce::Justification::centred);

        // Aguja o estroboscopio
        auto meter = top.reduced (10, 4);
        if (proc.iv (ids::view) == 2) paintHorizon (g, meter, active, cents, inTune);
        else if (proc.iv (ids::view) == 0)
        {
            const auto c = juce::Point<float> (meter.getCentreX(), meter.getBottom() - 8);
            const float R = juce::jmin (meter.getWidth() * 0.48f, meter.getHeight() * 0.95f);
            for (int k = -50; k <= 50; k += 5)
            {
                const float ang = juce::MathConstants<float>::pi * (1.0f + (k + 50) / 100.0f);
                const float r0 = R * (k % 25 == 0 ? 0.80f : 0.88f);
                g.setColour (k == 0 ? theme::bandColour (3) : theme::paper.withAlpha (k % 25 == 0 ? 0.7f : 0.35f));
                g.drawLine (c.x + std::cos (ang) * r0, c.y + std::sin (ang) * r0, c.x + std::cos (ang) * R, c.y + std::sin (ang) * R, k == 0 ? 3.0f : 1.4f);
                if (k % 25 == 0)
                {
                    g.setFont (theme::font (11.0f, 600));
                    g.drawText ((k > 0 ? "+" : "") + juce::String (k), juce::Rectangle<float> (c.x + std::cos (ang) * R * 0.68f - 20, c.y + std::sin (ang) * R * 0.68f - 8, 40, 16), juce::Justification::centred);
                }
            }
            if (active)
            {
                const float ang = juce::MathConstants<float>::pi * (1.0f + (juce::jlimit (-50.0f, 50.0f, cents) + 50) / 100.0f);
                g.setColour (col); g.drawLine (c.x, c.y, c.x + std::cos (ang) * R * 0.95f, c.y + std::sin (ang) * R * 0.95f, 4.0f);
                g.fillEllipse (c.x - 8, c.y - 8, 16, 16);
            }
        }
        else
        {
            // Estroboscopio: las bandas corren a la velocidad del desafinado y se paran al afinar
            auto band = meter.withSizeKeepingCentre (meter.getWidth(), meter.getHeight() * 0.5f);
            g.setColour (theme::paper.withAlpha (0.08f)); g.fillRoundedRectangle (band, 8.0f);
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (band.toNearestInt());
            const float period = 46.0f;
            for (int row = 0; row < 3; ++row)
            {
                const float rh = band.getHeight() / 3.0f, y0 = band.getY() + row * rh;
                const float off = std::fmod (strobePhase * (row + 1), period);
                g.setColour ((active ? col : theme::paper.withAlpha (0.3f)).withAlpha (0.75f - row * 0.18f));
                for (float x = band.getX() - period + off; x < band.getRight(); x += period) g.fillRect (x, y0 + 4, period * 0.5f, rh - 8);
            }
        }
        g.setColour (col); g.setFont (theme::font (14.0f, 700, 0.1f));
        juce::String status;
        if (active)
        {
            if (std::abs (cents) > 50.0f)   // lejos de la cuerda: cuantos semitonos
            {
                const int st = juce::roundToInt (std::abs (cents) / 100.0f);
                status = (cents > 0 ? T ("MUY ALTO: BAJA ") : T ("MUY BAJO: SUBE ")) + juce::String (juce::jmax (1, st)) + (st > 1 ? T (" SEMITONOS") : T (" SEMITONO"));
            }
            else status = inTune ? T ("AFINADO") : (cents > 0 ? T ("ALTO  +") : T ("BAJO  ")) + heq::theme::num (cents, 1) + " cents";
        }
        g.drawText (status,
                    juce::Rectangle<float> (meter.getX(), top.getBottom() - 4, meter.getWidth(), 18), juce::Justification::centred);

        // Cuerdas de la afinacion elegida: la que estas afinando, resaltada
        if (! stringNotes.empty())
        {
            a.removeFromTop (24);
            auto row = a.removeFromTop (34);
            const int n = (int) stringNotes.size();
            const float w = juce::jmin (96.0f, (row.getWidth() - (n - 1) * 8.0f) / n);
            auto rr = row.withSizeKeepingCentre (w * n + (n - 1) * 8.0f, row.getHeight());
            for (int i = 0; i < n; ++i)
            {
                auto b = rr.removeFromLeft (w); rr.removeFromLeft (8);
                const bool on = active && i == targetString;
                const auto c = on ? col : theme::paper.withAlpha (0.35f);
                g.setColour (on ? c.withAlpha (0.25f) : theme::paper.withAlpha (0.05f)); g.fillRoundedRectangle (b, 6.0f);
                g.setColour (c); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, on ? 2.0f : 1.0f);
                g.setFont (theme::font (9.0f, 700, 0.1f)); g.setColour (theme::paper.withAlpha (0.55f));
                g.drawText (juce::String (n - i), b.removeFromTop (12).translated (0, 2), juce::Justification::centred);
                g.setFont (theme::font (13.0f, 700)); g.setColour (on ? theme::paper : theme::paper.withAlpha (0.75f));
                g.drawText (tuner::noteName (stringNotes[(size_t) i], latin) + juce::String (tuner::octaveOf (stringNotes[(size_t) i])), b, juce::Justification::centred);
            }
        }

        // Historial: desviación de los ultimos 6 s
        a.removeFromTop (12);
        auto hist = a.withTrimmedRight (40);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("HISTORIAL (ÚLTIMOS 6 s)"), hist.removeFromTop (14), juce::Justification::centredLeft);
        const float mid = hist.getCentreY();
        for (int cts : { -50, -25, 0, 25, 50 })
        {
            const float y = mid - cts / 50.0f * hist.getHeight() * 0.5f;
            g.setColour (cts == 0 ? theme::bandColour (3).withAlpha (0.6f) : theme::paper.withAlpha (0.08f)); g.drawHorizontalLine ((int) y, hist.getX(), hist.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.setFont (theme::font (9.5f, 600));
            g.drawText ((cts > 0 ? "+" : "") + juce::String (cts), juce::Rectangle<float> (hist.getRight() + 4, y - 6, 34, 12), juce::Justification::centredLeft);
        }
        juce::Path p; bool started = false;
        const int N = (int) history.size();
        for (int i = 0; i < N; ++i)
        {
            const float v = history[(size_t) ((histPos + i) % N)];
            const float x = hist.getX() + hist.getWidth() * i / (float) (N - 1);
            if (v < -900) { started = false; continue; }
            const float y = mid - juce::jlimit (-50.0f, 50.0f, v) / 50.0f * hist.getHeight() * 0.5f;
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        g.setColour (kAccent); g.strokePath (p, juce::PathStrokeType (1.8f));
    }

private:
    void timerCallback() override
    {
        proc.latest (buf.data(), (int) buf.size());
        const int tIdx = proc.iv (ids::strings);
        if (tIdx != lastTuning) { stringNotes = tunings::notesOf (tIdx); lastTuning = tIdx; }
        auto rd = tuner::analyse (buf.data(), (int) buf.size(), proc.fs, proc.v (ids::ref), stringNotes.empty() ? tuner::transposeSemis (proc.iv (ids::transpose)) : 0);
        targetString = -1;
        if (rd.midi >= 0 && ! stringNotes.empty())
        {
            // la cuerda mas cercana manda: se mide contra su nota, aunque este a mas de medio tono
            const double note = 69.0 + 12.0 * std::log2 (rd.hz / proc.v (ids::ref));
            double bestD = 1e9;
            for (int i = 0; i < (int) stringNotes.size(); ++i)
                if (std::abs (note - stringNotes[(size_t) i]) < bestD) { bestD = std::abs (note - stringNotes[(size_t) i]); targetString = i; }
            rd.midi = stringNotes[(size_t) targetString];
            rd.cents = (float) ((note - rd.midi) * 100.0);
        }
        if (rd.midi >= 0 && rd.clarity > 0.6f)
        {
            if (rd.midi != shown.midi) smoothCents = rd.cents;
            shown = rd; sinceSeen = 0;
            smoothCents += 0.35f * (rd.cents - smoothCents);
        }
        else ++sinceSeen;
        strobePhase += (sinceSeen < 20 ? smoothCents : 0.0f) * 0.6f;
        history[(size_t) histPos] = sinceSeen < 3 ? smoothCents : -1000.0f;
        histPos = (histPos + 1) % (int) history.size();
        repaint();
    }
    DiapasonProcessor& proc;
    juce::Image plane;
    std::vector<float> buf;
    tuner::Reading shown;
    float smoothCents = 0, strobePhase = 0;
    int sinceSeen = 100, histPos = 0;
    std::array<float, 180> history = [] { std::array<float, 180> h {}; h.fill (-1000.0f); return h; }();
    std::vector<int> stringNotes;
    int lastTuning = -1, targetString = -1;
    float rollShown = 0.0f;

    // ------------------------------------------------------------------
    //  Horizonte artificial: nivelado = afinado. Se inclina hacia el lado
    //  al que te desvias (alto: hacia la derecha); 5 cents ya inclinan 19 grados.
    // ------------------------------------------------------------------
    void paintHorizon (juce::Graphics& g, juce::Rectangle<float> area, bool active, float cents, bool inTune)
    {
        using juce::Colour;
        const float R = juce::jmin (area.getWidth() * 0.5f, area.getHeight() * 0.5f) - 6.0f;
        const auto c = area.getCentre();
        // escala no lineal: mucha resolucion cerca de 0 (5 cents ya se ven), 50 cents o mas: 60 grados
        auto angOf = [] (float ct) { const float a = juce::jlimit (0.0f, 1.0f, std::abs (ct) / 50.0f); return (ct < 0 ? -1.0f : 1.0f) * 60.0f * std::sqrt (a); };
        const float target = active ? angOf (cents) : 0.0f;
        rollShown += 0.35f * (target - rollShown);
        const float roll = juce::degreesToRadians (rollShown);
        // esfera: cielo y tierra, girada
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (c));
            g.reduceClipRegion (clip);
            const auto rot = juce::AffineTransform::rotation (roll, c.x, c.y);
            juce::Path sky, ground;
            sky.addRectangle (c.x - R * 2, c.y - R * 2, R * 4, R * 2);
            ground.addRectangle (c.x - R * 2, c.y, R * 4, R * 2);
            g.setColour (active ? Colour (0xff2e7fc1) : Colour (0xff4a5563)); g.fillPath (sky, rot);
            g.setColour (active ? Colour (0xff8b5a2b) : Colour (0xff3b3530)); g.fillPath (ground, rot);
            g.setColour (juce::Colours::white);
            juce::Path hz; hz.startNewSubPath (c.x - R * 2, c.y); hz.lineTo (c.x + R * 2, c.y);
            g.strokePath (hz, juce::PathStrokeType (2.0f), rot);
            // escalera de cabeceo (decorativa, gira con el horizonte)
            for (int k : { -2, -1, 1, 2 })
            {
                juce::Path l; const float yy = c.y - k * R * 0.22f, half = R * (k % 2 == 0 ? 0.28f : 0.16f);
                l.startNewSubPath (c.x - half, yy); l.lineTo (c.x + half, yy);
                g.setColour (juce::Colours::white.withAlpha (0.7f)); g.strokePath (l, juce::PathStrokeType (1.2f), rot);
            }
        }
        // bisel y escala de alabeo (cents): 0, 5, 10, 20, 30, 50
        g.setColour (Colour (0xff1c1c1a)); g.drawEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (c), 6.0f);
        g.setColour (Colour (0xff55554e)); g.drawEllipse (juce::Rectangle<float> (R * 2 + 6, R * 2 + 6).withCentre (c), 2.0f);
        g.setFont (theme::font (9.0f, 700));
        for (int ct : { -50, -30, -20, -10, -5, 0, 5, 10, 20, 30, 50 })
        {
            const float an = juce::degreesToRadians (angOf ((float) ct));
            const float r0 = R - (ct == 0 ? 14.0f : (std::abs (ct) % 10 == 0 ? 12.0f : 8.0f));
            const juce::Point<float> p0 (c.x + std::sin (an) * r0, c.y - std::cos (an) * r0), p1 (c.x + std::sin (an) * (R - 2), c.y - std::cos (an) * (R - 2));
            g.setColour (ct == 0 ? theme::bandColour (3) : juce::Colours::white.withAlpha (0.85f));
            g.drawLine ({ p0, p1 }, ct == 0 ? 3.0f : 1.6f);
            if (std::abs (ct) == 10 || std::abs (ct) == 50)
                g.drawText ((ct > 0 ? "+" : "") + juce::String (ct), juce::Rectangle<float> (26, 12).withCentre ({ c.x + std::sin (an) * (R - 24), c.y - std::cos (an) * (R - 24) }), juce::Justification::centred);
        }
        // indice de alabeo: triangulo que gira con la esfera
        {
            juce::Path tri; tri.addTriangle (c.x, c.y - R + 16, c.x - 7, c.y - R + 28, c.x + 7, c.y - R + 28);
            g.setColour (inTune ? theme::bandColour (3) : Colour (0xfff2b544)); g.fillPath (tri, juce::AffineTransform::rotation (roll, c.x, c.y));
        }
        // avion fijo (en ambar; en verde cuando esta afinado)
        const auto plane = inTune ? theme::bandColour (3) : Colour (0xfff2b544);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (c.x - R * 0.55f, c.y + 2, c.x - R * 0.18f, c.y + 2, 6.0f); g.drawLine (c.x + R * 0.18f, c.y + 2, c.x + R * 0.55f, c.y + 2, 6.0f);
        g.setColour (plane);
        g.drawLine (c.x - R * 0.55f, c.y, c.x - R * 0.18f, c.y, 5.0f);
        g.drawLine (c.x - R * 0.18f, c.y, c.x - R * 0.10f, c.y + R * 0.08f, 5.0f);
        g.drawLine (c.x + R * 0.18f, c.y, c.x + R * 0.55f, c.y, 5.0f);
        g.drawLine (c.x + R * 0.18f, c.y, c.x + R * 0.10f, c.y + R * 0.08f, 5.0f);
        g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (c));
    }
};

class DiapasonPanel : public vintage::ModePanel
{
public:
    explicit DiapasonPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        ref = knob (ids::ref, T ("REFERENCIA"), kAccent, T ("Frecuencia del La. 440 Hz es el estándar; las orquestas suelen afinar a 442-443"));
        nota = combo (ids::notation, T ("NOTACIÓN"), T ("Do Re Mi o C D E"));
        nota->box->setItems ({ "Do Re Mi", "C D E" });
        tra = combo (ids::transpose, T ("INSTRUMENTO"), T ("Para instrumentos transpositores: muestra la nota escrita, no la que suena"));
        tra->box->setItems ({ "En Do (concierto)", T ("En Si bemol"), T ("En Mi bemol"), "En Fa" });
        vis = combo (ids::view, T ("VISTA"), T ("Aguja: rápida de leer. Estroboscopio: las bandas se paran al afinar, la más precisa"));
        vis->box->setItems ({ "Aguja", T ("Estroboscopio"), "Horizonte" });
        str = combo (ids::strings, T ("CUERDAS"), T ("Afinación del instrumento: el afinador te dice qué cuerda tocas y cuánto le falta. Cromático: cualquier nota"));
        {
            std::vector<std::pair<juce::String, juce::String>> items;
            for (auto& d : tunings::all()) items.push_back ({ T (d.group), T (d.name) });
            str->box->setGroupedItems (items);
        }
        mut = toggle (ids::mute, T ("SILENCIAR AL AFINAR"), theme::bandColour (0), T ("Corta la salida mientras afinas, como un afinador de pedal"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("AFINACIÓN"), kAccent);
        ui::paintGroup (g, g2, T ("LECTURA"), theme::bandColour (4));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 12;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.5f)); p.removeFromLeft (12); g2 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (4); auto l = r.removeFromLeft (r.getWidth() * 2 / 5); place (l, ref);
          place (r.removeFromTop (48), str); r.removeFromTop (8); mut->button.setBounds (r.removeFromTop (30)); }
        { auto r = g2.reduced (12, 14).withTrimmedTop (2); place (r.removeFromTop (46), nota); r.removeFromTop (4); place (r.removeFromTop (46), vis); r.removeFromTop (4); place (r.removeFromTop (46), tra); }
    }
private:
    Knob* ref {}; Combo* nota {}, * tra {}, * vis {}, * str {}; Toggle* mut {};
    juce::Rectangle<int> g1, g2;
};

juce::AudioProcessorEditor* DiapasonProcessor::createEditor()
{
    return new hs::ShellEditor (*this, T ("TUNING"), [] { return T ("AFINADOR · NO TOCA EL AUDIO"); },
        std::make_unique<DiapasonDisplay> (*this), std::make_unique<DiapasonPanel> (apvts), 960, 680, 230, false);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DiapasonProcessor(); }
#endif
