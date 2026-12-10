// ============================================================================
//  Sonrisa RS, by Hankins Studio
//  Subidas de un mando (referencia: Dada Life Endless Smile):
//   - Un solo mando, SUBIDA, que se automatiza a lo largo de la subida:
//     filtro que barre, distorsion que va entrando, eco al tempo y reverb
//     filtrada que crecen, y la imagen que se abre. Como el original.
//   - Movimiento (phaser) y pulso ritmico: opcionales, apagados de serie.
//   - Estilos: Subida (paso alto), Bajada (paso bajo, para las caidas),
//     Tension (mas distorsion y eco) y Espacio (sobre todo reverb).
//   - A 0 no hace nada: se puede dejar puesto todo el tema.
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
    static const juce::String amount { "rs_amount" }, style { "rs_style" }, rate { "rs_rate" }, verb { "rs_verb" }, reso { "rs_reso" }, width { "rs_width" },
                              drive { "rs_drive" }, echo { "rs_echo" }, motion { "rs_motion" }, pulse { "rs_pulse" };
}
static const juce::Colour kAccent = theme::bandColour (7);
static const char* kRates[] = { "1/4", "1/8", "1/16", "1/32" };
static const double kRateBeats[] = { 1.0, 0.5, 0.25, 0.125 };

static juce::AudioProcessorValueTreeState::ParameterLayout sonrisaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::amount, 1 }, T ("Subida"), NormalisableRange<float> (0, 100, 0.01f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::style, 1 }, T ("Estilo"), StringArray { "Subida", "Bajada", T ("Tensión"), "Espacio" }, 0));
    StringArray rates; for (auto* r : kRates) rates.add (r);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::rate, 1 }, T ("Pulso"), rates, 2));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::verb, 1 }, T ("Espacio máximo"), NormalisableRange<float> (0, 100, 0.1f), 60.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::reso, 1 }, T ("Resonancia"), NormalisableRange<float> (0, 100, 0.1f), 40.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::width, 1 }, T ("Anchura máxima"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::drive, 1 }, T ("Distorsión máxima"), NormalisableRange<float> (0, 100, 0.1f), 45.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::echo, 1 }, T ("Eco máximo"), NormalisableRange<float> (0, 100, 0.1f), 35.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::motion, 1 }, T ("Movimiento"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::pulse, 1 }, T ("Pulso rítmico"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> sonrisaPresets()
{
    using namespace ids;
    // Los presets dejan la SUBIDA a 0: se automatiza en el tema. Cambian el estilo y los topes.
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Como el original (Endless Smile): un solo mando que, al subir, filtra, distorsiona, mete eco
    // al tempo y una reverb filtrada. Estilos: 0 Subida, 1 Bajada, 2 Tension, 3 Espacio.
    // Pulso: 1 = corcheas, 2 = semicorcheas, 3 = fusas.
    return {
        P ("Instrumento/Mezcla completa", "Subida clásica",        { { style, 0 }, { verb, 60 }, { reso, 45 }, { width, 50 } }),
        P ("Instrumento/Mezcla completa", "Subida suave al estribillo", { { style, 0 }, { verb, 40 }, { reso, 20 }, { width, 30 }, { drive, 20 }, { echo, 20 } }),
        P ("Instrumento/Mezcla completa", "Banda que se aleja",    { { style, 1 }, { verb, 55 }, { reso, 30 }, { width, 30 } }),
        P ("Instrumento/Mezcla completa", "Tensión máxima",        { { style, 2 }, { verb, 50 }, { reso, 55 }, { width, 60 }, { drive, 70 }, { echo, 50 } }),
        P ("Instrumento/Bus de batería", "Batería que se abre",    { { style, 0 }, { verb, 50 }, { reso, 35 }, { width, 70 } }),
        P ("Instrumento/Bus de batería", "Redoble final (fusas)",  { { style, 2 }, { rate, 3 }, { pulse, 60 }, { verb, 45 }, { reso, 55 }, { width, 70 } }),
        P ("Instrumento/Bus de batería", "Batería rota",           { { style, 2 }, { verb, 40 }, { reso, 40 }, { width, 50 }, { drive, 85 }, { echo, 30 } }),
        P ("Instrumento/Voz", "Voz que sube al cielo",             { { style, 3 }, { verb, 75 }, { reso, 25 }, { width, 60 } }),
        P ("Instrumento/Voz", "Voz de teléfono antes del drop",    { { style, 1 }, { verb, 20 }, { reso, 70 }, { width, 0 } }),
        P ("Instrumento/Voz", "Eco que crece",                     { { style, 0 }, { verb, 50 }, { reso, 20 }, { width, 50 }, { drive, 10 }, { echo, 70 } }),
        P ("Instrumento/Teclados y sintes", "Subida con pulso de semicorcheas", { { style, 2 }, { rate, 2 }, { pulse, 50 }, { verb, 50 }, { reso, 50 }, { width, 60 } }),
        P ("Instrumento/Teclados y sintes", "Pad que se disuelve", { { style, 3 }, { verb, 90 }, { reso, 15 }, { width, 80 } }),
        P ("Instrumento/Teclados y sintes", "Lead con barrido",    { { style, 0 }, { verb, 35 }, { reso, 65 }, { width, 40 }, { motion, 30 } }),
        P ("Tarea/Caídas", "Caída al puente (paso bajo)",          { { style, 1 }, { verb, 40 }, { reso, 40 }, { width, 20 } }),
        P ("Tarea/Caídas", "Teléfono antes del drop",              { { style, 1 }, { verb, 20 }, { reso, 70 }, { width, 0 } }),
        P ("Tarea/Caídas", "Hundirse en la cinta",                 { { style, 1 }, { verb, 30 }, { reso, 30 }, { width, 20 }, { drive, 50 }, { echo, 40 } }),
        P ("Tarea/Transiciones", "Barrido corto",                  { { style, 0 }, { verb, 25 }, { reso, 60 }, { width, 40 } }),
        P ("Tarea/Transiciones", "Respirar en corcheas",           { { style, 2 }, { rate, 1 }, { pulse, 40 }, { verb, 30 }, { reso, 30 }, { width, 40 } }),
        P ("Tarea/Transiciones", "Disolverse en el espacio",       { { style, 3 }, { verb, 90 }, { reso, 15 }, { width, 80 } }),
        P ("Tarea/Transiciones", "Movimiento lento (phaser)",      { { style, 0 }, { verb, 40 }, { reso, 30 }, { width, 50 }, { motion, 50 } }),
    };
}

// ============================================================================
class SonrisaProcessor : public hs::PluginBase
{
public:
    SonrisaProcessor() : PluginBase (sonrisaLayout(), "Sonrisa", sonrisaPresets(), "Sonrisa RS") {}

    double getTailLengthSeconds() const override { return 4.0; }

    void prepare (double sr, int, int) override
    {
        // reverb: 8 lineas largas (sin el timbre metalico de las lineas cortas) + difusion de entrada
        const int lens[8] { 1171, 1361, 1583, 1777, 1993, 2213, 2417, 2659 };
        for (int i = 0; i < 8; ++i) { verbLen[(size_t) i] = juce::jmax (8, (int) (lens[i] * sr / 44100.0 * 1.6)); verbBuf[(size_t) i].assign ((size_t) verbLen[(size_t) i] + 2, 0.0f); }
        const int dl[4] { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) { difLen[(size_t) i] = juce::jmax (4, (int) (dl[i] * sr / 44100.0)); difBuf[(size_t) i].assign ((size_t) difLen[(size_t) i] + 2, 0.0f); }
        for (auto& b : echoBuf) b.assign ((size_t) (2.5 * sr) + 4, 0.0f);
        resetState();
    }

    void resetState() override
    {
        for (auto& c : filt) for (auto& f : c) f.reset();
        for (auto& b : verbBuf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : difBuf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : echoBuf) std::fill (b.begin(), b.end(), 0.0f);
        verbPos.fill (0); difPos.fill (0); echoPos = 0; damp.fill (0.0); wetHp.fill (0.0); wetLp.fill (0.0); echoLp.fill (0.0); echoHp.fill (0.0);
        for (auto& c : ap) for (auto& a : c) { a.z = 0; }
        aS = 0; lfo = 0; gatePhase = 0; lastCut = -1; lastStyle = -1; energy = 0;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) if (*b > 20.0 && *b < 400.0) bpm = *b;
                if (auto ppq = pos->getPpqPosition()) hostPpq = *ppq, havePpq = true;
            }
        const int n = buffer.getNumSamples();
        const double target = v (ids::amount) / 100.0;
        const int st = juce::jlimit (0, 3, iv (ids::style));
        if (target <= 0.0 && aS < 1e-4 && energy < 1e-9) { aS = 0; return; }   // en blanco: intacto

        const double kSm = 1.0 - std::exp (-1.0 / (0.03 * fs));
        const double reso = v (ids::reso) / 100.0, verbMax = v (ids::verb) / 100.0, widthMax = v (ids::width) / 100.0;
        const double driveMax = v (ids::drive) / 100.0, echoMax = v (ids::echo) / 100.0;
        const double motion = v (ids::motion) / 100.0, pulse = v (ids::pulse) / 100.0;
        const double beatLen = 60.0 / bpm.load() * kRateBeats[juce::jlimit (0, 3, iv (ids::rate))] * fs;
        const int echoLen = juce::jlimit (16, (int) echoBuf[0].size() - 2, (int) (60.0 / bpm.load() * 0.75 * fs));   // corchea con puntillo
        const double hpC = std::exp (-2.0 * juce::MathConstants<double>::pi * 350.0 / fs), lpC = std::exp (-2.0 * juce::MathConstants<double>::pi * 7000.0 / fs);
        const double dampC = std::exp (-2.0 * juce::MathConstants<double>::pi * 5500.0 / fs);
        energy = 0;

        for (int i = 0; i < n; ++i)
        {
            aS += kSm * (target - aS);
            const double a = aS;
            // --- filtro que barre (se recalcula cada 16 muestras) ---
            if ((i & 15) == 0 || st != lastStyle)
            {
                const double q = 0.707 + reso * 4.0 * a;
                if (st == 1) { const double fc = 20000.0 * std::pow (300.0 / 20000.0, std::pow (a, 1.2)); for (auto& c : filt) { c[0].lowPass (std::min (fc, 0.45 * fs), fs, q); c[1].lowPass (std::min (fc, 0.45 * fs), fs, 0.707); } }
                else { const double fc = 20.0 * std::pow (st == 3 ? 40.0 : 100.0, std::pow (a, 1.5)); for (auto& c : filt) { c[0].highPass (fc, fs, q); c[1].highPass (fc, fs, 0.707); } }
                // la cola de la reverb se alarga con la subida (1,5 s .. 4 s; Espacio llega mas lejos)
                const double rt = 1.5 + (st == 3 ? 4.5 : 2.5) * a;
                for (int k = 0; k < 8; ++k) verbG[(size_t) k] = std::pow (10.0, -3.0 * verbLen[(size_t) k] / (rt * fs));
                lastStyle = st;
            }
            // --- pulso al tempo (opcional) ---
            double gate = 1.0;
            if (pulse > 0.0)
            {
                gatePhase += 1.0 / beatLen; if (gatePhase >= 1.0) gatePhase -= 1.0;
                const double depth = pulse * juce::jlimit (0.0, 1.0, (a - 0.35) / 0.5);
                const double shape = gatePhase < 0.5 ? 1.0 : std::exp (-(gatePhase - 0.5) * 18.0);
                gate = 1.0 - depth * (1.0 - shape);
            }
            // --- movimiento: phaser (opcional) ---
            double apC = 0.0, phaserMix = 0.0;
            if (motion > 0.0)
            {
                lfo += (0.15 + 3.5 * a * a) / fs; if (lfo > 1.0) lfo -= 1.0;
                const double sweep = 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * lfo);
                const double apF = 300.0 * std::pow (12.0, sweep);
                const double tanv = std::tan (juce::MathConstants<double>::pi * std::min (apF, 0.4 * fs) / fs);
                apC = (tanv - 1.0) / (tanv + 1.0);
                phaserMix = 0.45 * motion * std::min (1.0, a * 1.4);
            }
            // --- distorsion que va entrando (mas en Tension, menos en Espacio) ---
            const double dAmt = driveMax * (st == 2 ? 1.0 : st == 3 ? 0.3 : 0.65) * a * a;
            const double drive = 1.0 + 9.0 * dAmt, dNorm = 1.0 / std::pow (drive, 0.85);

            double in[2] { buffer.getSample (0, i), buffer.getSample (nCh > 1 ? 1 : 0, i) };
            double x[2] {};
            for (int c = 0; c < 2; ++c)
            {
                const int cc = c < nCh ? c : 0;
                double y = filt[(size_t) cc][1].process (filt[(size_t) cc][0].process (in[c]));
                if (c >= nCh) y = x[0];
                if (dAmt > 0.0005) y = std::tanh (drive * y) * dNorm;
                x[c] = y;
            }
            // --- eco al tempo (ping-pong filtrado), el envio crece con la subida ---
            const double eSend = echoMax * std::pow (a, 1.5) * (st == 2 ? 1.2 : st == 3 ? 0.6 : 1.0);
            double eOut[2] {};
            {
                const int rp = (echoPos - echoLen + (int) echoBuf[0].size()) % (int) echoBuf[0].size();
                for (int c = 0; c < 2; ++c) eOut[c] = echoBuf[(size_t) c][(size_t) rp];
                const double fbE = 0.32 + 0.28 * a;
                for (int c = 0; c < 2; ++c)
                {
                    // cada repeticion pierde graves y agudos: suena a eco de cinta, no a copia digital
                    double fbx = eOut[1 - c];
                    echoLp[(size_t) c] = fbx + lpC * (echoLp[(size_t) c] - fbx); fbx = echoLp[(size_t) c];
                    echoHp[(size_t) c] = fbx + hpC * (echoHp[(size_t) c] - fbx); fbx -= echoHp[(size_t) c];
                    const double injE = c == 0 ? 0.5 * (x[0] + x[1]) * eSend : 0.0;
                    echoBuf[(size_t) c][(size_t) echoPos] = (float) (fbx * fbE + injE);
                }
                echoPos = (echoPos + 1) % (int) echoBuf[0].size();
            }
            // --- reverb filtrada: el envio crece con la subida ---
            const double send = verbMax * std::pow (a, 1.3) * (st == 3 ? 1.5 : 1.0);
            double wet[2] {};
            {
                double d = 0.5 * (x[0] + x[1] + eOut[0] + eOut[1]) * send;
                for (int k = 0; k < 4; ++k)   // difusion de entrada
                {
                    auto& b = difBuf[(size_t) k]; const double z = b[(size_t) difPos[(size_t) k]];
                    const double w = d + 0.7 * z; b[(size_t) difPos[(size_t) k]] = (float) w; d = z - 0.7 * w;
                    difPos[(size_t) k] = (difPos[(size_t) k] + 1) % difLen[(size_t) k];
                }
                double o[8]; for (int k = 0; k < 8; ++k) o[k] = verbBuf[(size_t) k][(size_t) verbPos[(size_t) k]];
                // Hadamard 8x8
                double h[8]; for (int k = 0; k < 8; ++k) h[k] = o[k];
                for (int len = 1; len < 8; len <<= 1)
                    for (int s0 = 0; s0 < 8; s0 += len << 1)
                        for (int j = s0; j < s0 + len; ++j) { const double u = h[j], v2 = h[j + len]; h[j] = u + v2; h[j + len] = u - v2; }
                for (int k = 0; k < 8; ++k)
                {
                    double fbv = h[k] * 0.35355339 * verbG[(size_t) k];
                    damp[(size_t) k] = fbv + dampC * (damp[(size_t) k] - fbv);
                    verbBuf[(size_t) k][(size_t) verbPos[(size_t) k]] = (float) (damp[(size_t) k] + d * ((k & 1) ? -0.5 : 0.5));
                    verbPos[(size_t) k] = (verbPos[(size_t) k] + 1) % verbLen[(size_t) k];
                }
                const double rawL = 0.5 * (o[0] - o[2] + o[4] - o[6]), rawR = 0.5 * (o[1] - o[3] + o[5] - o[7]);
                const double raw[2] { rawL, rawR };
                for (int c = 0; c < 2; ++c)   // reverb filtrada: sin graves que emborronen ni agudos que piquen
                {
                    double w = raw[c];
                    wetLp[(size_t) c] = w + lpC * (wetLp[(size_t) c] - w); w = wetLp[(size_t) c];
                    wetHp[(size_t) c] = w + hpC * (wetHp[(size_t) c] - w); w -= wetHp[(size_t) c];
                    wet[c] = w;
                }
            }
            for (int c = 0; c < nCh; ++c)
            {
                double y = x[c];
                if (phaserMix > 0.0)
                {
                    double z = y;
                    for (auto& st2 : ap[(size_t) c]) { const double out = apC * z + st2.z; st2.z = z - apC * out; z = out; }
                    y = (1.0 - phaserMix) * y + phaserMix * z;
                }
                y = y * gate + wet[c] + eOut[c] * 0.8;
                buffer.setSample (c, i, (float) y);
            }
            // --- anchura (M/S) ---
            if (nCh > 1)
            {
                const double w = 1.0 + widthMax * a;
                const double L = buffer.getSample (0, i), R = buffer.getSample (1, i), M = 0.5 * (L + R), S = 0.5 * (L - R) * w;
                buffer.setSample (0, i, (float) (M + S)); buffer.setSample (1, i, (float) (M - S));
            }
            energy = std::max (energy, wet[0] * wet[0] + wet[1] * wet[1] + eOut[0] * eOut[0] + eOut[1] * eOut[1]);
        }
        shownAmount = (float) aS;
        shownPhase = (float) gatePhase;
    }

    std::atomic<float> shownAmount { 0 };
    std::atomic<float> shownPhase { 0 };   // fase del pulso (0..1): luces de la pantalla
    std::atomic<double> bpm { 120.0 };
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Sonrisa RS"; }

private:
    struct AP { double z = 0; };
    std::array<std::array<dyn::Biquad, 2>, 2> filt;
    std::array<std::array<AP, 4>, 2> ap;
    std::array<std::vector<float>, 8> verbBuf;
    std::array<int, 8> verbLen {}, verbPos {};
    std::array<double, 8> verbG {}, damp {};
    std::array<std::vector<float>, 4> difBuf;
    std::array<int, 4> difLen {}, difPos {};
    std::array<std::vector<float>, 2> echoBuf;
    int echoPos = 0;
    std::array<double, 2> wetHp {}, wetLp {}, echoLp {}, echoHp {};
    double aS = 0, lfo = 0, gatePhase = 0, lastCut = -1, energy = 0, hostPpq = 0;
    bool havePpq = false;
    int lastStyle = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SonrisaProcessor)
};

// ============================================================================
class SonrisaDisplay : public juce::Component, private juce::Timer
{
public:
    explicit SonrisaDisplay (SonrisaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~SonrisaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        const int st = juce::jlimit (0, 3, proc.iv (ids::style));
        static const char* tt[] = { "DESPEGUE · EL MANDO ES LA ALTURA", "ATERRIZAJE · EL MANDO ES EL DESCENSO", "DESPEGUE A FONDO · MÁS DISTORSIÓN Y ECO", "ASCENSO HACIA LAS NUBES" };
        g.drawText (T (tt[st]), title, juce::Justification::centredLeft);
        a.removeFromTop (6);
        auto side = a.removeFromRight (juce::jmin (300.0f, a.getWidth() * 0.3f));
        a.removeFromRight (16);
        paintScene (g, a, st);
        paintStages (g, side, st);
    }

private:
    float shown = 0.0f, shake = 0.0f; double now = 0;
    void timerCallback() override
    {
        const float target = proc.shownAmount.load();
        shown += 0.35f * (target - shown);
        now += 1.0 / 30.0;
        repaint();
    }

    // trayectoria: carrera por la pista, rotacion y ascenso. s = 0..1
    static juce::Point<float> pathAt (float s, juce::Rectangle<float> S, float ground, bool landing)
    {
        const float u = landing ? 1.0f - s : s;   // el aterrizaje es el despegue al reves
        const float x0 = S.getX() + S.getWidth() * 0.08f, x1 = S.getRight() - S.getWidth() * 0.06f;
        const float roll = 0.3f;   // primer 30 %: rodando
        const float xx = x0 + (x1 - x0) * u;
        float h = 0.0f;
        if (u > roll) { const float k = (u - roll) / (1.0f - roll); h = k * k * (3.0f - 2.0f * k) * 0.55f + k * 0.45f * k; }
        const float top = S.getY() + S.getHeight() * 0.14f;
        const float px = landing ? S.getX() + S.getRight() - xx : xx;
        return { px, ground - 12.0f - (ground - 12.0f - top) * juce::jmin (1.0f, h) };
    }

    void paintScene (juce::Graphics& g, juce::Rectangle<float> S, int st)
    {
        using juce::Colour;
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (S.toNearestInt());
        const bool landing = st == 1;
        const float amt = juce::jlimit (0.0f, 1.0f, shown);
        const float alt = landing ? 1.0f - amt : amt;
        // cielo: se aclara con la altura (y al bajar se oscurece hacia la pista)
        juce::ColourGradient sky (Colour (0xff0d1f33).interpolatedWith (Colour (0xff1f4f7a), alt * 0.6f), S.getX(), S.getY(),
                                  Colour (0xff2b5d86).interpolatedWith (Colour (0xffe0913c), 0.25f * (1.0f - alt)), S.getX(), S.getBottom(), false);
        g.setGradientFill (sky); g.fillRoundedRectangle (S, 6.0f);
        g.setColour (theme::paper.withAlpha (0.22f));
        for (int k = 0; k < 22; ++k) g.fillEllipse (S.getX() + std::fmod (k * 83.1f, S.getWidth()), S.getY() + std::fmod (k * 37.9f, S.getHeight() * 0.5f), 1.6f, 1.6f);

        // pista
        const float ground = S.getBottom() - S.getHeight() * 0.16f;
        g.setColour (Colour (0xff17222c)); g.fillRect (S.withTop (ground));
        auto rw = juce::Rectangle<float> (S.getX(), ground + 6, S.getWidth(), (S.getBottom() - ground) * 0.55f);
        g.setColour (Colour (0xff2c353f)); g.fillRect (rw);
        g.setColour (theme::paper.withAlpha (0.8f));
        for (float xx = rw.getX() + 8; xx < rw.getRight(); xx += 34) g.fillRect (xx, rw.getCentreY() - 1.5f, 18.0f, 3.0f);
        for (float xx = rw.getX() + 4; xx < rw.getRight(); xx += 24)   // luces de borde
        {
            g.setColour (Colour (0xfff2b544).withAlpha (0.85f)); g.fillEllipse (xx, rw.getY() - 2, 3.5f, 3.5f);
            g.setColour (Colour (0xffcfe6f2).withAlpha (0.7f)); g.fillEllipse (xx + 12, rw.getBottom() - 1, 3.5f, 3.5f);
        }
        // umbral de cabecera
        {
            const float tx = landing ? S.getRight() - S.getWidth() * 0.06f : S.getX() + S.getWidth() * 0.04f;
            g.setColour (theme::paper.withAlpha (0.85f));
            for (int k = 0; k < 4; ++k) g.fillRect (tx, rw.getY() + 3 + k * (rw.getHeight() - 6) / 4.0f, 14.0f, (rw.getHeight() - 6) / 6.0f);
        }

        // nubes (en Espacio, y unas pocas en el resto)
        const float verbStage = (float) (proc.v (ids::verb) / 100.0 * std::pow (amt, 1.3) * (st == 3 ? 1.4 : 1.0));
        auto cloud = [&] (float cx, float cy, float w, float al)
        {
            g.setColour (juce::Colours::white.withAlpha (al));
            g.fillEllipse (cx - w * 0.5f, cy - w * 0.12f, w, w * 0.24f);
            g.fillEllipse (cx - w * 0.28f, cy - w * 0.22f, w * 0.4f, w * 0.26f);
            g.fillEllipse (cx - w * 0.02f, cy - w * 0.26f, w * 0.34f, w * 0.3f);
        };
        const int nClouds = st == 3 ? 7 : 3;
        for (int k = 0; k < nClouds; ++k)
        {
            const float cy = S.getY() + S.getHeight() * (0.12f + 0.1f * (k % 4));
            const float cx = S.getX() + std::fmod (k * 211.0f + (float) now * (6.0f + k * 2.0f), S.getWidth() + 200.0f) - 100.0f;
            cloud (cx, cy, 110.0f + 30.0f * (k % 3), (st == 3 ? 0.10f + 0.25f * verbStage : 0.07f));
        }

        // trayectoria: punteada por delante, solida por detras
        juce::Path full, done;
        for (int i = 0; i <= 80; ++i)
        {
            const float s = i / 80.0f; const auto p = pathAt (s, S, ground, landing);
            if (i == 0) full.startNewSubPath (p); else full.lineTo (p);
            if (s <= amt) { if (i == 0) done.startNewSubPath (p); else done.lineTo (p); }
        }
        { juce::Path d; const float dl[] = { 6.0f, 6.0f }; juce::PathStrokeType (1.6f).createDashedStroke (d, full, dl, 2); g.setColour (Colour (0xffe0913c).withAlpha (0.55f)); g.fillPath (d); }
        juce::ColourGradient tg (theme::bandColour (4).withAlpha (0.2f), S.getX(), 0, Colour (0xfff2b544), S.getRight(), 0, false);
        g.setGradientFill (tg); g.strokePath (done, juce::PathStrokeType (3.0f + 3.0f * (float) (proc.v (ids::width) / 100.0) * amt, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // avion: posicion y cabeceo segun la tangente de la trayectoria
        const auto P = pathAt (amt, S, ground, landing), P2 = pathAt (juce::jmin (1.0f, amt + 0.01f), S, ground, landing), P0 = pathAt (juce::jmax (0.0f, amt - 0.01f), S, ground, landing);
        float ang = std::atan2 (P2.y - P0.y, P2.x - P0.x);
        const float moveStage = (float) (proc.v (ids::motion) / 100.0) * juce::jmin (1.0f, amt * 1.4f) + 0.3f * amt * amt * (float) (proc.v (ids::drive) / 100.0);
        const float wob = alt > 0.05f ? moveStage * 2.5f * std::sin ((float) now * 9.0f) : 0.0f;
        const float W = juce::jmin (170.0f, S.getWidth() * 0.16f);
        {
            juce::Graphics::ScopedSaveState s2 (g);
            g.addTransform (juce::AffineTransform::rotation (ang).translated (P.x, P.y + wob));
            juce::Path fus;
            fus.startNewSubPath (W * 0.5f, 0); fus.quadraticTo (W * 0.5f, -W * 0.08f, W * 0.34f, -W * 0.09f);
            fus.lineTo (-W * 0.3f, -W * 0.07f); fus.lineTo (-W * 0.46f, -W * 0.26f); fus.lineTo (-W * 0.52f, -W * 0.26f); fus.lineTo (-W * 0.5f, 0.0f);
            fus.quadraticTo (0, W * 0.05f, W * 0.5f, 0); fus.closeSubPath();
            g.setColour (theme::paper); g.fillPath (fus);
            g.setColour (Colour (0xff142c40));
            g.fillRoundedRectangle (-W * 0.12f, -W * 0.01f, W * 0.34f, W * 0.04f, 2.0f);
            for (int k = 0; k < 6; ++k) g.fillEllipse (-W * 0.2f + k * W * 0.08f, -W * 0.06f, 3.2f, 3.2f);
            g.setColour (kAccent); g.fillRect (-W * 0.48f, -W * 0.015f, W * 0.94f, 2.0f);
            if (alt < 0.32f)   // tren fuera cerca del suelo
            {
                g.setColour (Colour (0xff142c40));
                g.drawLine (W * 0.05f, W * 0.03f, W * 0.05f, W * 0.1f, 2.0f); g.fillEllipse (W * 0.05f - 4, W * 0.09f, 8, 8);
                g.drawLine (W * 0.36f, W * 0.02f, W * 0.36f, W * 0.08f, 1.6f); g.fillEllipse (W * 0.36f - 3, W * 0.075f, 6, 6);
            }
            // luces: en Tension parpadean al tempo del pulso
            const float pulseStage = (float) (proc.v (ids::pulse) / 100.0) * juce::jlimit (0.0f, 1.0f, (amt - 0.35f) / 0.5f);
            const bool on = pulseStage > 0.0f ? proc.shownPhase.load() < 0.5f : true;
            const float la = pulseStage > 0.0f ? (on ? 1.0f : 0.15f) : 0.8f;
            for (auto lp : { juce::Point<float> (-W * 0.5f, -W * 0.26f), juce::Point<float> (W * 0.0f, W * 0.04f) })
            {
                const auto lc = lp.y < 0 ? Colour (0xffff4d4d) : Colour (0xffffffff);
                if (pulseStage > 0.0f && on) { g.setColour (lc.withAlpha (0.35f * pulseStage)); g.fillEllipse (lp.x - 14, lp.y - 14, 28, 28); }
                g.setColour (lc.withAlpha (la)); g.fillEllipse (lp.x - 3, lp.y - 3, 6, 6);
            }
        }
        // estela de velocidad mientras rueda
        if (alt > 0.01f && alt < 0.3f)
        {
            g.setColour (theme::paper.withAlpha (0.3f));
            for (int k = 0; k < 4; ++k) g.drawLine (P.x - W * 0.7f - k * 18, ground - 4 - k * 5, P.x - W * 0.55f - k * 18, ground - 4 - k * 5, 1.2f);
        }
        // bruma de reverb (Espacio): el avion se mete en las nubes
        if (st == 3 && verbStage > 0.05f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.14f * verbStage)); g.fillRect (S);
            for (int k = 0; k < 3; ++k)
            {
                const float cx = S.getX() + std::fmod (k * 337.0f + (float) now * (14.0f + 5.0f * k), S.getWidth() + 260.0f) - 130.0f;
                cloud (cx, S.getY() + S.getHeight() * (0.2f + 0.12f * k), 200.0f + 40.0f * k, 0.35f * juce::jmin (1.0f, verbStage * 1.3f));
            }
        }

        // lectura grande: porcentaje y fase
        static const char* sn[] = { "SUBIDA", "BAJADA", "TENSIÓN", "ESPACIO" };
        const char* phase = amt < 0.005f ? (landing ? "EN TIERRA" : "EN CABECERA")
                          : landing ? (amt > 0.7f ? "TOMA DE TIERRA" : amt > 0.3f ? "APROXIMACIÓN" : "DESCENSO")
                                    : (amt < 0.3f ? "CARRERA" : amt < 0.4f ? "ROTACIÓN" : amt < 0.9f ? "ASCENSO" : "CRUCERO");
        auto box = juce::Rectangle<float> (S.getX() + 12, S.getY() + 12, 170, 66);
        g.setColour (Colour (0xff142c40).withAlpha (0.85f)); g.fillRoundedRectangle (box, 6.0f);
        g.setColour (Colour (0xfff2b544)); g.setFont (theme::font (30.0f, 700));
        g.drawText (juce::String (juce::roundToInt (amt * 100)) + " %", box.removeFromTop (40).translated (0, 4), juce::Justification::centred);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (9.5f, 700, 0.16f));
        g.drawText (T (sn[st]) + T (" · ") + T (phase), box, juce::Justification::centred);
    }

    void paintStages (juce::Graphics& g, juce::Rectangle<float> a, int st)
    {
        const float amt = juce::jlimit (0.0f, 1.0f, shown);
        g.setColour (theme::paper.withAlpha (0.7f)); g.setFont (theme::font (9.0f, 700, 0.15f));
        g.drawText (T ("QUÉ ACTÚA AHORA"), a.removeFromTop (14), juce::Justification::centredLeft);
        struct Stage { const char* name; float v; juce::Colour col; };
        const float vb = (float) (proc.v (ids::verb) / 100.0 * std::pow (amt, 1.3) * (st == 3 ? 1.4 : 1.0));
        Stage stages[] {
            { st == 1 ? "FILTRO (PASO BAJO)" : "FILTRO (PASO ALTO)", std::pow (amt, 1.2f), theme::bandColour (0) },
            { "ESPACIO", juce::jlimit (0.0f, 1.0f, vb), theme::bandColour (4) },
            { "DISTORSIÓN", (float) (proc.v (ids::drive) / 100.0 * (st == 2 ? 1.0 : st == 3 ? 0.3 : 0.65)) * amt * amt, theme::bandColour (0) },
            { "ECO AL TEMPO", (float) juce::jlimit (0.0, 1.0, proc.v (ids::echo) / 100.0 * std::pow (amt, 1.5) * (st == 2 ? 1.2 : st == 3 ? 0.6 : 1.0)), theme::bandColour (6) },
            { "MOVIMIENTO", (float) (proc.v (ids::motion) / 100.0) * juce::jmin (1.0f, amt * 1.4f), theme::bandColour (2) },
            { "PULSO AL TEMPO", (float) (proc.v (ids::pulse) / 100.0) * juce::jlimit (0.0f, 1.0f, (amt - 0.35f) / 0.5f), theme::bandColour (1) },
            { "ANCHURA", amt * (float) (proc.v (ids::width) / 100.0), theme::bandColour (5) } };
        const float rowH = juce::jmin (40.0f, a.getHeight() / 7.0f);
        auto rows = a.withSizeKeepingCentre (a.getWidth(), rowH * 7);
        for (auto& s : stages)
        {
            auto row = rows.removeFromTop (rowH).reduced (0, 5);
            g.setColour (theme::paper.withAlpha (0.75f)); g.setFont (theme::font (9.5f, 700, 0.12f));
            g.drawText (T (s.name), row.removeFromTop (13), juce::Justification::centredLeft);
            auto bar = row.withTrimmedTop (2);
            g.setColour (theme::paper.withAlpha (0.1f)); g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (s.col.withAlpha (0.85f)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, s.v)), 4.0f);
        }
    }

    SonrisaProcessor& proc;
    juce::Image plane;
};

class SonrisaPanel : public vintage::ModePanel
{
public:
    explicit SonrisaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        amt = knob (ids::amount, T ("SUBIDA"), kAccent, T ("El mando que se automatiza: de 0 (nada) a 100 (todo). Súbelo a lo largo de la subida"));
        sty = combo (ids::style, T ("ESTILO"), T ("Subida: paso alto. Bajada: paso bajo, para caídas. Tensión: más distorsión y eco. Espacio: sobre todo reverb"));
        sty->box->setItems ({ "Subida", "Bajada", T ("Tensión"), "Espacio" });
        rat = combo (ids::rate, T ("FIGURA"), T ("Figura del pulso rítmico (si PULSO está por encima de 0)"));
        rat->box->setItems ({ "1/4", "1/8", "1/16", "1/32" });
        vrb = knob (ids::verb, T ("ESPACIO MÁX."), theme::bandColour (4), T ("Cuánta reverb hay con la subida al 100 %"));
        res = knob (ids::reso, T ("RESONANCIA"), theme::bandColour (0), T ("Cuánto silba el filtro al barrer"));
        wid = knob (ids::width, T ("ANCHURA MÁX."), theme::bandColour (5), T ("Cuánto se abre la imagen al llegar arriba"));
        drv = knob (ids::drive, T ("DISTORSIÓN"), theme::bandColour (0), T ("Cuánta distorsión entra al llegar arriba (más en Tensión)"));
        eco = knob (ids::echo, T ("ECO"), theme::bandColour (4), T ("Eco al tempo (corchea con puntillo), filtrado, que crece con la subida"));
        mov = knob (ids::motion, T ("MOVIMIENTO"), theme::bandColour (2), T ("Opcional: phaser que gira cada vez más rápido. A 0, apagado"));
        pul = knob (ids::pulse, T ("PULSO"), theme::bandColour (1), T ("Opcional: pulso rítmico al tempo en la segunda mitad. A 0, apagado"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("EL MANDO"), kAccent);
        ui::paintGroup (g, g2, T ("ESTILO"), theme::bandColour (1));
        ui::paintGroup (g, g3, T ("TOPES AL 100 %"), theme::bandColour (4));
        ui::paintGroup (g, g4, T ("OPCIONAL"), theme::bandColour (2));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.15f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.17f)); p.removeFromLeft (12);
        g3 = p.removeFromLeft (juce::roundToInt (t * 0.45f)); p.removeFromLeft (12); g4 = p;
        { auto r = g1.reduced (8, 12).withTrimmedTop (6); place (r, amt); }
        { auto r = g2.reduced (10, 14).withTrimmedTop (4); place (r.removeFromTop (48), sty); r.removeFromTop (12); place (r.removeFromTop (48), rat); }
        { auto r = g3.reduced (8, 14).withTrimmedTop (8); const int w = r.getWidth() / 5; place (r.removeFromLeft (w), drv); place (r.removeFromLeft (w), eco); place (r.removeFromLeft (w), vrb); place (r.removeFromLeft (w), res); place (r, wid); }
        { auto r = g4.reduced (8, 14).withTrimmedTop (8); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), mov); place (r, pul); }
    }
private:
    Knob* amt {}, * vrb {}, * res {}, * wid {}, * drv {}, * eco {}, * mov {}, * pul {}; Combo* sty {}, * rat {};
    juce::Rectangle<int> g1, g2, g3, g4;
};

juce::AudioProcessorEditor* SonrisaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "SONRISA RS", [] { return T ("SUBIDAS DE UN MANDO · SIN LATENCIA"); },
        std::make_unique<SonrisaDisplay> (*this), std::make_unique<SonrisaPanel> (apvts), 1180, 680, 250);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SonrisaProcessor(); }
#endif
