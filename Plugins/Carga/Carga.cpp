// ============================================================================
//  Carga Pesada FT, by Hankins Studio
//  Engordador de un mando (referencia: Dada Life Sausage Fattener):
//   - CARGA: sube la entrada contra un compresor rapido y una saturacion
//     sobremuestreada; el volumen se compensa solo, asi que lo que se oye es
//     la "gordura", no el "mas fuerte".
//   - COLOR: inclina el tono que entra en la saturacion (oscuro / brillante)
//     y lo deshace a la salida a medias: cambia el caracter, no la EQ.
//   - Caracter: Clasico, Valvula (pares), Cinta (suave) y Bruto.
//   - Proteger graves: el sub pasa limpio por debajo de 120 Hz.
//   - Mezcla en paralelo alineada (sin filtrado de peine).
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
    static const juce::String fat { "ft_fat" }, color { "ft_color" }, character { "ft_character" }, protect { "ft_protect" },
        comp { "ft_comp" }, out { "ft_out" }, mix { "ft_mix" };
}
static const juce::Colour kAccent = theme::bandColour (0);

struct CharInfo { double bias, maxDrive, comp; const char* name; };
static const CharInfo kChars[] = { { 0.05, 4.0, 1.0, "Clásico" }, { 0.28, 3.2, 0.7, "Válvula" }, { 0.02, 2.4, 0.5, "Cinta" }, { 0.12, 7.0, 1.4, "Bruto" } };

static juce::AudioProcessorValueTreeState::ParameterLayout cargaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::fat, 1 }, T ("Carga"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::color, 1 }, T ("Color"), NormalisableRange<float> (0, 100, 0.1f), 50.0f,
             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 45 ? T ("Oscuro ") + String (roundToInt (50 - v)) : v > 55 ? T ("Brillante ") + String (roundToInt (v - 50)) : T ("Neutro"); })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::character, 1 }, T ("Carácter"), StringArray { T ("Clásico"), T ("Válvula"), "Cinta", "Bruto" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::protect, 1 }, T ("Proteger graves"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::comp, 1 }, T ("Compensar volumen"), true));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::out, 1 }, T ("Salida"), NormalisableRange<float> (-18, 12, 0.01f), 0.0f,
             AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; })));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::mix, 1 }, T ("Mezcla"), NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> cargaPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Caracter: 0 Clasico, 1 Valvula, 2 Cinta, 3 Bruto. "Carga" es la cantidad de saturacion;
    // "Color" inclina hacia graves (bajo) o agudos (alto). Referencias de uso: saturacion de bus y
    // de pistas en las guias de Soundtoys (Decapitator), FabFilter (Saturn) y Sound On Sound:
    // poca carga en voces y buses (calor), mas en bombo, bajo y sintes, y en paralelo para densidad.
    return {
        P ("Instrumento/Voz", "Calor discreto",             { { fat, 20 }, { color, 50 }, { character, 1 } }),
        P ("Instrumento/Voz", "Rap al frente",              { { fat, 30 }, { color, 58 }, { character, 1 }, { mix, 60 } }),
        P ("Instrumento/Voz", "Cinta (más densa)",          { { fat, 35 }, { color, 45 }, { character, 2 }, { mix, 70 } }),
        P ("Instrumento/Voz", "Megáfono sucio",             { { fat, 70 }, { color, 70 }, { character, 3 }, { mix, 80 } }),
        P ("Instrumento/Bombo", "Pegada gorda",             { { fat, 45 }, { color, 55 }, { character, 0 } }),
        P ("Instrumento/Bombo", "808 que se oye",           { { fat, 60 }, { color, 62 }, { character, 3 }, { protect, 1 } }),
        P ("Instrumento/Bombo", "Redondo de cinta",         { { fat, 40 }, { color, 40 }, { character, 2 }, { protect, 1 } }),
        P ("Instrumento/Caja", "Caja con cuerpo",           { { fat, 40 }, { color, 45 }, { character, 1 } }),
        P ("Instrumento/Caja", "Caja rota",                 { { fat, 70 }, { color, 60 }, { character, 3 }, { mix, 60 } }),
        P ("Instrumento/Caja", "Cinta empujada",            { { fat, 50 }, { color, 50 }, { character, 2 } }),
        P ("Instrumento/Bus de batería", "Aplastado",       { { fat, 55 }, { color, 52 }, { character, 0 }, { mix, 50 } }),
        P ("Instrumento/Bus de batería", "Cinta de bus",    { { fat, 30 }, { color, 48 }, { character, 2 } }),
        P ("Instrumento/Bus de batería", "Polvo de vinilo", { { fat, 40 }, { color, 35 }, { character, 2 } }),
        P ("Instrumento/Bajo", "Bajo redondo",              { { fat, 35 }, { color, 40 }, { character, 2 }, { protect, 1 } }),
        P ("Instrumento/Bajo", "Bajo que ruge",             { { fat, 65 }, { color, 60 }, { character, 3 }, { protect, 1 } }),
        P ("Instrumento/Bajo", "Se oye en el móvil",        { { fat, 50 }, { color, 65 }, { character, 1 }, { protect, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Muro de guitarras", { { fat, 45 }, { color, 48 }, { character, 2 } }),
        P ("Instrumento/Guitarra eléctrica", "Limpia con válvula", { { fat, 30 }, { color, 52 }, { character, 1 } }),
        P ("Instrumento/Guitarra eléctrica", "Fuzz",          { { fat, 80 }, { color, 55 }, { character, 3 }, { mix, 70 } }),
        P ("Instrumento/Piano", "Piano de cinta",           { { fat, 30 }, { color, 45 }, { character, 2 } }),
        P ("Instrumento/Piano", "Piano roto (lo-fi)",       { { fat, 60 }, { color, 35 }, { character, 3 }, { mix, 50 } }),
        P ("Instrumento/Piano", "Válvula suave",            { { fat, 20 }, { color, 50 }, { character, 1 } }),
        P ("Instrumento/Teclados y sintes", "Lead que corta", { { fat, 55 }, { color, 65 }, { character, 0 } }),
        P ("Instrumento/Teclados y sintes", "Bajo sinte gordo", { { fat, 60 }, { color, 45 }, { character, 3 }, { protect, 1 } }),
        P ("Instrumento/Teclados y sintes", "Pad cálido",   { { fat, 30 }, { color, 40 }, { character, 2 } }),
        P ("Tarea/Paralelo", "Densidad en paralelo",        { { fat, 75 }, { color, 50 }, { character, 3 }, { mix, 30 } }),
        P ("Tarea/Paralelo", "Cinta en paralelo",           { { fat, 60 }, { color, 45 }, { character, 2 }, { mix, 35 } }),
        P ("Tarea/Mezcla y máster", "Un punto de calor",    { { fat, 15 }, { color, 48 }, { character, 1 } }),
        P ("Tarea/Mezcla y máster", "Cinta en el máster",   { { fat, 20 }, { color, 50 }, { character, 2 } }),
        P ("Tarea/Mezcla y máster", "Salchicha clásica",    { { fat, 70 }, { color, 55 }, { character, 0 } }),
    };
}

// ============================================================================
class CargaProcessor : public hs::PluginBase
{
public:
    CargaProcessor() : PluginBase (cargaLayout(), "Carga", cargaPresets(), "Carga Pesada FT") {}

    // latencia fija (la de la saturacion sobremuestreada) para que mover CARGA no salte
    int currentLatency() const override { return sat.latencySamples (output.structure (2) == 1); }
    // caracter y "encendido" (CARGA > 0) cambian con fundido: sin saltos al empezar a cargar
    void requestStructure() override { output.requestStructure ({ iv (ids::character), v (ids::fat) > 0.0005f ? 1 : 0, iv (hs::cid::quality) }); }
    bool supportsQuality() const override { return true; }

    void prepare (double sr, int maxBlock, int nCh) override
    {
        const int mb = juce::jmax (maxBlock, 512);
        sat.prepare (sr, mb, nCh);
        satLatency = sat.latencySamples();
        origIn.setSize (2, mb); lowTmp.setSize (2, mb);
        resetState();
    }

    void resetState() override
    {
        for (auto& c : xo) for (auto& f : c) f.reset();
        for (auto& c : xh) for (auto& f : c) f.reset();
        for (auto& c : tilt) for (auto& f : c) f.reset();
        for (auto& r : dryRing) r.fill (0); for (auto& r : lowRing) r.fill (0);
        wpos = 0; env = 0; gr = 0; rmsIn = rmsOut = 0; compGain = 1; outGainS = -1; lastColor = -2;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        sat.setHighQuality (output.structure (2) == 1);
        satLatency = sat.latencySamples();
        if (origIn.getNumSamples() < n) { origIn.setSize (2, n, false, false, true); lowTmp.setSize (2, n, false, false, true); }
        for (int c = 0; c < nCh; ++c) origIn.copyFrom (c, 0, buffer, c, 0, n);
        const float fat = juce::jmax (0.0005f, v (ids::fat) / 100.0f);
        const float outT = (float) dyn::dbToGain (v (ids::out));
        if (outGainS < 0) outGainS = outT;
        if (output.structure (1) == 0)   // en blanco: la senal original, con el mismo retraso
        {
            for (int i = 0; i < n; ++i)
            {
                const int rd = (wpos - satLatency + kRing) & (kRing - 1);
                for (int c = 0; c < nCh; ++c)
                {
                    dryRing[(size_t) c][(size_t) wpos] = origIn.getSample (c, i);
                    lowRing[(size_t) c][(size_t) wpos] = 0.0f;
                    buffer.setSample (c, i, dryRing[(size_t) c][(size_t) rd]);
                }
                wpos = (wpos + 1) & (kRing - 1);
            }
            applyOut (buffer, nCh, n, outT);
            meterPush (buffer, nCh, n, 0.0f);
            return;
        }
        const auto& ch = kChars[juce::jlimit (0, 3, output.structure (0))];
        const bool protect = bv (ids::protect), compOn = bv (ids::comp);
        const float mix = v (ids::mix) / 100.0f;
        const double color = (v (ids::color) - 50.0) / 50.0;   // -1 .. +1
        if (std::abs (color - lastColor) > 1e-4)
        {
            for (auto& c : tilt) { c[0].highShelf (900.0, fs, 6.0 * color); c[1].highShelf (900.0, fs, -3.0 * color); }
            for (auto& c : xo) { c[0].lowPass (120.0, fs); c[1].lowPass (120.0, fs); }
            for (auto& c : xh) { c[0].highPass (120.0, fs); c[1].highPass (120.0, fs); }
            lastColor = color;
        }

        // 1) graves aparte (si se protegen), color, empuje de entrada y compresor rapido enlazado
        // el empuje de entrada va de la carga anterior a la nueva muestra a muestra (sin clics al moverla)
        if (fatPrev < 0.0f) fatPrev = fat;
        const bool fatMoving = std::abs (fat - fatPrev) > 1.0e-6f;
        double drive = dyn::dbToGain (24.0 * fat);
        const double att = std::exp (-1.0 / (0.003 * fs)), rel = std::exp (-1.0 / (0.08 * fs)), grRel = std::exp (-1.0 / (0.06 * fs));
        double ratio = 1.0 + 5.0 * fat * ch.comp;
        const double thr = -14.0;
        float grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            if (fatMoving)
            {
                const double fi = fatPrev + (fat - fatPrev) * (double) (i + 1) / (double) n;
                drive = dyn::dbToGain (24.0 * fi); ratio = 1.0 + 5.0 * fi * ch.comp;
            }
            double pk = 0;
            for (int c = 0; c < nCh; ++c)
            {
                double x = buffer.getSample (c, i), low = 0;
                if (protect)   // cruce Linkwitz-Riley a 120 Hz: graves + agudos = paso todo
                {
                    low = xo[(size_t) c][1].process (xo[(size_t) c][0].process (x));
                    x = xh[(size_t) c][1].process (xh[(size_t) c][0].process (x));
                }
                lowTmp.setSample (c, i, (float) low);
                x = tilt[(size_t) c][0].process (x) * drive;
                pk = std::max (pk, std::abs (x));
                buffer.setSample (c, i, (float) x);
            }
            env = pk > env ? att * env + (1 - att) * pk : rel * env + (1 - rel) * pk;
            const double over = dyn::gainToDb (env) - thr;
            const double target = over > 0 ? over * (1.0 - 1.0 / ratio) : 0.0;
            gr = target > gr ? target : grRel * gr + (1 - grRel) * target;
            grMax = std::max (grMax, (float) gr);
            const float g = (float) dyn::dbToGain (-gr);
            for (int c = 0; c < nCh; ++c) buffer.setSample (c, i, buffer.getSample (c, i) * g);
        }
        fatPrev = fat;

        // 2) saturacion sobremuestreada (lleva "satLatency" muestras de retraso)
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) n);
        sat.process (block, juce::jmin (1.0f, 0.75f * fat + 0.25f * juce::jmin (1.0f, fat * 20.0f)), ch.bias, ch.maxDrive);

        // 3) medio color de vuelta, compensacion de volumen, graves y mezcla (todo alineado)
        const double kr = 1.0 - std::exp (-1.0 / (0.3 * fs)), kg = 1.0 - std::exp (-1.0 / (0.05 * fs));
        for (int i = 0; i < n; ++i)
        {
            const int rd = (wpos - satLatency + kRing) & (kRing - 1);
            double eIn = 0, eOut = 0; float dry[2] {}, low[2] {};
            for (int c = 0; c < nCh; ++c)
            {
                dryRing[(size_t) c][(size_t) wpos] = origIn.getSample (c, i);
                lowRing[(size_t) c][(size_t) wpos] = lowTmp.getSample (c, i);
                dry[c] = dryRing[(size_t) c][(size_t) rd]; low[c] = lowRing[(size_t) c][(size_t) rd];
                const double y = tilt[(size_t) c][1].process (buffer.getSample (c, i));
                eIn += (double) dry[c] * dry[c]; eOut += y * y;
                buffer.setSample (c, i, (float) y);
            }
            wpos = (wpos + 1) & (kRing - 1);
            rmsIn += kr * (eIn - rmsIn); rmsOut += kr * (eOut - rmsOut);
            double target = compOn ? std::sqrt ((rmsIn + 1e-12) / (rmsOut + 1e-12)) : 1.0 / std::pow (drive, 0.55);
            compGain += (juce::jlimit (0.06, 4.0, target) - compGain) * kg;
            for (int c = 0; c < nCh; ++c)
            {
                const float y = (float) (buffer.getSample (c, i) * compGain) + low[c];
                buffer.setSample (c, i, mix * y + (1.0f - mix) * dry[c]);
            }
        }
        currentGR = grMax;
        applyOut (buffer, nCh, n, outT);
        meterPush (buffer, nCh, n, grMax);
    }

    struct Col { float in = 0, out = 0, gr = 0; };
    hs::ScopeRing<Col, 360> scope;
    std::atomic<float> currentGR { 0 };
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Carga Pesada FT"; }

private:
    static constexpr int kRing = 1024;
    void applyOut (juce::AudioBuffer<float>& b, int nCh, int n, float target)
    {
        const float step = (target - outGainS) / (float) n;
        for (int c = 0; c < nCh; ++c) { float g = outGainS; auto* x = b.getWritePointer (c); for (int i = 0; i < n; ++i) { g += step; x[i] *= g; } }
        outGainS = target;
    }
    void meterPush (const juce::AudioBuffer<float>& out, int nCh, int n, float grNow)
    {
        float pIn = 0, pOut = 0;
        for (int c = 0; c < nCh; ++c) { pOut = std::max (pOut, out.getMagnitude (c, 0, n)); pIn = std::max (pIn, origIn.getMagnitude (c, 0, n)); }
        accIn = std::max (accIn, pIn); accOut = std::max (accOut, pOut); accGr = std::max (accGr, grNow); accN += n;
        const int hop = juce::jmax (32, (int) (fs * 0.012));
        while (accN >= hop) { scope.push ({ accIn, accOut, accGr }); accN -= hop; accIn = accOut = accGr = 0; }
    }

    vintage::Saturation sat;
    std::array<std::array<dyn::Biquad, 2>, 2> xo, xh, tilt;
    juce::AudioBuffer<float> origIn, lowTmp;
    std::array<std::array<float, kRing>, 2> dryRing {}, lowRing {};
    int wpos = 0, satLatency = 0, accN = 0;
    float fatPrev = -1.0f;
    double env = 0, gr = 0, rmsIn = 0, rmsOut = 0, compGain = 1, lastColor = -2;
    float outGainS = -1, accIn = 0, accOut = 0, accGr = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CargaProcessor)
};

// ============================================================================
class CargaDisplay : public juce::Component, private juce::Timer
{
public:
    explicit CargaDisplay (CargaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); }
    ~CargaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("LA BODEGA SE LLENA CON LA CARGA · SE AGACHA AL COMPRIMIR"), title, juce::Justification::centredLeft);
        a.removeFromTop (6);
        // la onda manda: el avion ocupa menos de la mitad
        auto side = a.removeFromRight (a.getWidth() * 0.56f);
        a.removeFromRight (16);
        paintScene (g, a);
        paintScope (g, side);
    }

private:
    float squat = 0.0f, squatV = 0.0f, grShown = 0.0f;
    void timerCallback() override
    {
        // muelle: se agacha rapido con la compresion y vuelve con algo de rebote
        float grNow = 0.0f;   // pico de compresion de los ultimos ~100 ms
        for (int i = 0; i < 8; ++i) grNow = std::max (grNow, proc.scope.ago (i).gr);
        grShown = grNow > grShown ? grNow : grShown + 0.25f * (grNow - grShown);
        const float target = juce::jlimit (0.0f, 1.0f, grNow / 12.0f);
        const float k = target > squat ? 260.0f : 90.0f, d = target > squat ? 18.0f : 8.0f, dt = 1.0f / 30.0f;
        squatV += (k * (target - squat) - d * squatV) * dt;
        squat = juce::jlimit (-0.15f, 1.2f, squat + squatV * dt);
        repaint();
    }

    void paintItem (juce::Graphics& g, juce::Rectangle<float> b, int ch, juce::Colour light, int idx)
    {
        using juce::Colour;
        const float shade = 0.85f + 0.15f * std::sin (idx * 2.3f);
        if (ch == 0)   // Clasico: cajas de carton con cinta
        {
            g.setColour (Colour (0xffb98a52).withMultipliedBrightness (shade).interpolatedWith (light, 0.12f)); g.fillRoundedRectangle (b, 2.0f);
            g.setColour (Colour (0xffe6c48a)); g.fillRect (b.getCentreX() - 2, b.getY(), 4.0f, b.getHeight());
            g.setColour (Colour (0x55000000)); g.drawRoundedRectangle (b, 2.0f, 1.0f);
        }
        else if (ch == 1)   // Valvula: bidones
        {
            const auto c = Colour (0xffa63a2a).withMultipliedBrightness (shade).interpolatedWith (light, 0.1f);
            g.setColour (c); g.fillRoundedRectangle (b.reduced (1, 0), b.getWidth() * 0.18f);
            g.setColour (c.brighter (0.35f)); g.fillEllipse (b.getX() + 1, b.getY() - 2, b.getWidth() - 2, 6);
            g.setColour (Colour (0x55000000));
            g.drawHorizontalLine ((int) (b.getY() + b.getHeight() * 0.33f), b.getX() + 1, b.getRight() - 1);
            g.drawHorizontalLine ((int) (b.getY() + b.getHeight() * 0.66f), b.getX() + 1, b.getRight() - 1);
        }
        else if (ch == 2)   // Cinta: bobinas
        {
            const float rr = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
            const auto cc = b.getCentre();
            g.setColour (Colour (0xff3b2f2a)); g.fillEllipse (cc.x - rr, cc.y - rr, rr * 2, rr * 2);
            g.setColour (Colour (0xffc9cdd2).interpolatedWith (light, 0.15f)); g.drawEllipse (cc.x - rr + 1, cc.y - rr + 1, rr * 2 - 2, rr * 2 - 2, 2.0f);
            g.fillEllipse (cc.x - rr * 0.3f, cc.y - rr * 0.3f, rr * 0.6f, rr * 0.6f);
            g.setColour (Colour (0xff3b2f2a)); g.fillEllipse (cc.x - rr * 0.1f, cc.y - rr * 0.1f, rr * 0.2f, rr * 0.2f);
        }
        else   // Bruto: contenedores de acero
        {
            g.setColour (Colour (0xffd2621f).withMultipliedBrightness (shade).interpolatedWith (light, 0.1f)); g.fillRect (b);
            g.setColour (Colour (0x44000000));
            for (float xx = b.getX() + 3; xx < b.getRight(); xx += 4) g.drawVerticalLine ((int) xx, b.getY() + 1, b.getBottom() - 1);
            g.setColour (Colour (0xff6e2c0c)); g.drawRect (b, 1.2f);
        }
    }

    void paintScene (juce::Graphics& g, juce::Rectangle<float> S)
    {
        using juce::Colour;
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (S.toNearestInt());
        const float fat = proc.v (ids::fat) / 100.0f, colorP = proc.v (ids::color) / 100.0f;
        const int ch = juce::jlimit (0, 3, proc.iv (ids::character));
        // fondo: plataforma de carga de noche
        juce::ColourGradient bg (Colour (0xff0f2133), S.getX(), S.getY(), Colour (0xff22405c), S.getX(), S.getBottom(), false);
        g.setGradientFill (bg); g.fillRoundedRectangle (S, 6.0f);
        const float ground = S.getBottom() - S.getHeight() * 0.14f;
        g.setColour (Colour (0xff17222c)); g.fillRect (S.withTop (ground));
        g.setColour (Colour (0xfff2b544).withAlpha (0.6f));
        for (float xx = S.getX() + 10; xx < S.getRight(); xx += 46) g.fillRect (xx, ground + (S.getBottom() - ground) * 0.45f, 24.0f, 3.0f);
        // focos de la plataforma
        for (float fx : { 0.2f, 0.8f })
        {
            juce::Path cone; const float lx = S.getX() + S.getWidth() * fx;
            cone.addTriangle (lx, S.getY(), lx - S.getWidth() * 0.18f, ground, lx + S.getWidth() * 0.18f, ground);
            g.setColour (Colour (0x0dffffff)); g.fillPath (cone);
        }

        // geometria del carguero (morro a la derecha)
        // tamano: que quepan la deriva por arriba y el tren por abajo
        const float L = juce::jmin (S.getWidth() * 0.86f, (ground - S.getY() - 90.0f) / 0.38f);
        const float x0 = S.getCentreX() - L * 0.5f, fh = L * 0.17f;            // largo y alto del fuselaje
        const float gearH = L * 0.075f * (1.0f - 0.45f * juce::jlimit (0.0f, 1.0f, squat));
        const float wheelR = L * 0.022f;
        const float fy = ground - wheelR * 2.0f * (1.0f - 0.12f * juce::jlimit (0.0f, 1.0f, squat)) - gearH - fh;   // techo del fuselaje
        auto P = [&] (float u, float v) { return juce::Point<float> (x0 + L * u, fy + fh * v); };

        // sombra
        g.setColour (Colour (0x66000000)); g.fillEllipse (x0 + L * 0.05f, ground - 5, L * 0.9f, 12 + 8 * squat);

        juce::Path fus;
        fus.startNewSubPath (P (0.97f, 0.62f));
        fus.quadraticTo (P (1.0f, 0.3f), P (0.9f, 0.08f));        // morro
        fus.lineTo (P (0.86f, 0.0f));
        fus.lineTo (P (0.2f, 0.0f));
        fus.lineTo (P (0.05f, -0.75f));                             // deriva
        fus.lineTo (P (-0.02f, -0.75f));
        fus.lineTo (P (0.0f, 0.15f));
        fus.lineTo (P (0.06f, 0.55f));                              // rampa trasera
        fus.lineTo (P (0.22f, 1.0f));
        fus.lineTo (P (0.86f, 1.0f));
        fus.quadraticTo (P (0.95f, 0.95f), P (0.97f, 0.62f));
        fus.closeSubPath();
        juce::ColourGradient fg (Colour (0xffc9d1d8), 0, fy, Colour (0xff7d8994), 0, fy + fh, false);
        g.setGradientFill (fg); g.fillPath (fus);
        g.setColour (Colour (0xff4f5b66)); g.strokePath (fus, juce::PathStrokeType (1.5f));
        // estabilizador, ventanas de cabina y franja
        g.setColour (Colour (0xffa9b3bc)); g.fillRoundedRectangle (P (-0.03f, -0.7f).x, P (0, -0.7f).y, L * 0.12f, fh * 0.1f, 2.0f);
        g.setColour (Colour (0xff142c40));
        for (int k = 0; k < 3; ++k) g.fillRoundedRectangle (P (0.89f + k * 0.022f, 0.18f).x, P (0, 0.18f).y, L * 0.018f, fh * 0.14f, 2.0f);
        g.setColour (kAccent); g.fillRect (P (0.2f, 0.12f).x, P (0, 0.12f).y, L * 0.66f, 3.0f);
        g.setColour (Colour (0xff142c40).withAlpha (0.8f)); g.setFont (theme::font (juce::jmax (10.0f, fh * 0.16f), 800, 0.1f));
        g.drawText ("HS", juce::Rectangle<float> (P (0.0f, -0.5f).x, P (0, -0.5f).y, L * 0.06f, fh * 0.3f), juce::Justification::centred);

        // bodega en corte: la luz cambia con el COLOR (oscuro = calida, brillante = fria)
        const auto light = Colour (0xffe0913c).interpolatedWith (Colour (0xffd4ecff), colorP);
        auto hold = juce::Rectangle<float> (P (0.2f, 0.2f).x, P (0, 0.2f).y, L * 0.62f, fh * 0.72f);
        juce::ColourGradient hg (light.withAlpha (0.35f), hold.getCentreX(), hold.getY(), Colour (0xff0b1724), hold.getCentreX(), hold.getBottom(), false);
        g.setColour (Colour (0xff0b1724)); g.fillRoundedRectangle (hold, 4.0f);
        g.setGradientFill (hg); g.fillRoundedRectangle (hold, 4.0f);
        g.setColour (Colour (0xff4f5b66)); g.drawRoundedRectangle (hold, 4.0f, 2.0f);
        // costillas
        g.setColour (Colour (0x22ffffff));
        for (float xx = hold.getX() + 14; xx < hold.getRight(); xx += hold.getWidth() / 12.0f) g.drawVerticalLine ((int) xx, hold.getY() + 2, hold.getBottom() - 2);

        // carga: de la cola al morro, primero la fila de abajo
        const int cols = 8, rows = 2, slots = cols * rows;
        const int nItems = juce::roundToInt (fat * slots);
        const float cw = (hold.getWidth() - 12) / cols, rh = (hold.getHeight() - 10) / rows;
        for (int i = 0; i < nItems; ++i)
        {
            const int row = i / cols, col = i % cols;
            auto b = juce::Rectangle<float> (hold.getX() + 6 + col * cw, hold.getBottom() - 5 - (row + 1) * rh, cw, rh).reduced (2.5f, 2.0f);
            if (ch == 1) b = b.withSizeKeepingCentre (b.getWidth() * 0.72f, b.getHeight());
            paintItem (g, b, ch, light, i);
        }

        // ala alta y motores (por encima de la bodega)
        {
            auto wing = juce::Rectangle<float> (P (0.38f, -0.06f).x, P (0, -0.06f).y, L * 0.3f, fh * 0.1f);
            g.setColour (Colour (0xffa9b3bc)); g.fillRoundedRectangle (wing, 3.0f);
            for (float u : { 0.43f, 0.56f })
            {
                auto eng = juce::Rectangle<float> (P (u, 0.02f).x, P (0, 0.02f).y, L * 0.08f, fh * 0.16f);
                g.setColour (Colour (0xff7d8994)); g.fillRoundedRectangle (eng, fh * 0.07f);
                g.setColour (Colour (0xff2c353f)); g.fillRect (eng.getRight() - 2, eng.getY() - fh * 0.1f, 2.5f, eng.getHeight() + fh * 0.2f);
            }
        }

        // tren: las patas se acortan y las ruedas se aplastan con la compresion
        const float sq = juce::jlimit (0.0f, 1.0f, squat);
        for (float u : { 0.32f, 0.38f, 0.83f })
        {
            const float gx = P (u, 0).x, top = fy + fh;
            g.setColour (Colour (0xff3b4651)); g.fillRect (gx - 2.5f, top, 5.0f, gearH);
            g.setColour (Colour (0xff8c98a3)); g.fillRect (gx - 4.0f, top + gearH * 0.35f, 8.0f, gearH * 0.2f);   // amortiguador
            const float ww = wheelR * 2.0f * (1.0f + 0.12f * sq), wh = wheelR * 2.0f * (1.0f - 0.12f * sq);
            g.setColour (Colour (0xff1b1f24)); g.fillEllipse (gx - ww * 0.5f, ground - wh, ww, wh);
            g.setColour (Colour (0xff5c6670)); g.fillEllipse (gx - ww * 0.18f, ground - wh * 0.68f, ww * 0.36f, wh * 0.36f);
        }

        // lectura
        static const char* cn[] = { "CLÁSICO · CAJAS", "VÁLVULA · BIDONES", "CINTA · BOBINAS", "BRUTO · CONTENEDORES" };
        auto box = juce::Rectangle<float> (S.getX() + 12, S.getY() + 10, S.getWidth() - 24, proc.bv (ids::protect) ? 54.0f : 42.0f);
        g.setColour (Colour (0xff142c40).withAlpha (0.85f)); g.fillRoundedRectangle (box, 6.0f);
        box.reduce (10, 4);
        auto num = box.removeFromLeft (84);
        g.setColour (Colour (0xfff2b544)); g.setFont (theme::font (24.0f, 700));
        g.drawText (juce::String (juce::roundToInt (fat * 100)) + " %", num, juce::Justification::centredLeft);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (9.5f, 700, 0.14f));
        g.drawText (T (cn[ch]), box.removeFromTop (14), juce::Justification::centredLeft);
        g.setColour (theme::bandColour (2)); g.setFont (theme::font (9.5f, 700, 0.1f));
        g.drawText (T ("COMPRIME ") + heq::theme::num (grShown, 1) + " dB", box.removeFromTop (14), juce::Justification::centredLeft);
        if (proc.bv (ids::protect)) { g.setColour (theme::bandColour (3)); g.drawText (T ("GRAVES PROTEGIDOS"), box.removeFromTop (14), juce::Justification::centredLeft); }
    }

    void paintScope (juce::Graphics& g, juce::Rectangle<float> a)
    {
        g.setColour (theme::paper.withAlpha (0.7f)); g.setFont (theme::font (9.0f, 700, 0.15f));
        auto hdr = a.removeFromTop (14);
        g.drawText (T ("ENTRADA Y SALIDA"), hdr, juce::Justification::centredLeft);
        {
            auto lg = hdr.withTrimmedLeft (160); g.setFont (theme::font (8.5f, 700, 0.08f));
            g.setColour (theme::paper.withAlpha (0.85f)); g.drawText (T ("— ENTRADA"), lg.removeFromLeft (80), juce::Justification::centredLeft);
            g.setColour (kAccent); g.drawText (T ("■ SALIDA"), lg.removeFromLeft (70), juce::Justification::centredLeft);
            g.setColour (theme::bandColour (2)); g.drawText (T ("— COMPRESIÓN"), lg, juce::Justification::centredLeft);
        }
        a.removeFromTop (4);
        auto plot = a.withTrimmedRight (28);
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 4;
        auto yv = [&] (float lin) { return juce::jlimit (0.0f, 1.0f, ((float) dyn::gainToDb (lin) + 48.0f) / 48.0f) * hh; };
        for (float db : { 0.0f, -24.0f })
        {
            const float o = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * hh;
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) (mid - o), plot.getX(), plot.getRight()); g.drawHorizontalLine ((int) (mid + o), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.setFont (theme::font (9.0f, 600));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getRight() + 4, mid - o - 6, 26, 12), juce::Justification::centredLeft);
        }
        const int N = 360; const float dx = plot.getWidth() / (float) (N - 1);
        auto env = [&] (bool out)
        {
            juce::Path p;
            for (int i = 0; i < N; ++i) { const auto& c = proc.scope.ago (N - 1 - i); const float px = plot.getX() + i * dx, h = yv (out ? c.out : c.in); if (i == 0) p.startNewSubPath (px, mid - h); else p.lineTo (px, mid - h); }
            for (int i = N - 1; i >= 0; --i) { const auto& c = proc.scope.ago (N - 1 - i); p.lineTo (plot.getX() + i * dx, mid + yv (out ? c.out : c.in)); }
            p.closeSubPath(); return p;
        };
        g.setColour (kAccent.withAlpha (0.45f)); g.fillPath (env (true));
        g.setColour (kAccent); g.strokePath (env (true), juce::PathStrokeType (1.0f));
        g.setColour (theme::paper.withAlpha (0.85f)); g.strokePath (env (false), juce::PathStrokeType (1.0f));
        juce::Path grp;
        for (int i = 0; i < N; ++i) { const float px = plot.getX() + i * dx, py = plot.getY() + juce::jlimit (0.0f, 1.0f, proc.scope.ago (N - 1 - i).gr / 24.0f) * plot.getHeight() * 0.5f; if (i == 0) grp.startNewSubPath (px, py); else grp.lineTo (px, py); }
        g.setColour (theme::bandColour (2)); g.strokePath (grp, juce::PathStrokeType (1.4f));
    }

    CargaProcessor& proc;
    juce::Image plane;
};

class CargaPanel : public vintage::ModePanel
{
public:
    explicit CargaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        fat = knob (ids::fat, T ("CARGA"), kAccent, T ("Cuánta compresión y saturación entra. El volumen se compensa solo: oyes la gordura, no el volumen"));
        col = knob (ids::color, T ("COLOR"), theme::bandColour (1), T ("Hacia la izquierda, más oscuro y redondo; hacia la derecha, más brillante y agresivo"));
        chr = combo (ids::character, T ("CARÁCTER"), T ("Clásico: equilibrado. Válvula: armónicos pares, cálido. Cinta: suave. Bruto: sin miramientos"));
        chr->box->setItems ({ T ("Clásico"), T ("Válvula"), "Cinta", "Bruto" });
        pro = toggle (ids::protect, T ("PROTEGER GRAVES"), theme::bandColour (4), T ("El sub (por debajo de 120 Hz) pasa limpio y no se embarra"));
        cmp = toggle (ids::comp, T ("COMPENSAR VOLUMEN"), theme::bandColour (4), T ("Iguala el volumen al de la entrada para comparar con honestidad"));
        out = knob (ids::out, T ("SALIDA"), theme::bandColour (5), T ("Ganancia final"));
        mix = knob (ids::mix, T ("MEZCLA"), theme::bandColour (5), T ("Por debajo de 100 %, compresión en paralelo: cuerpo sin perder la pegada"));
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("CARGA"), kAccent);
        ui::paintGroup (g, g2, T ("CARÁCTER"), theme::bandColour (1));
        ui::paintGroup (g, g3, T ("SALIDA"), theme::bandColour (5));
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.36f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.34f)); p.removeFromLeft (12); g3 = p;
        { auto r = g1.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), fat); place (r, col); }
        { auto r = g2.reduced (12, 14).withTrimmedTop (4); place (r.removeFromTop (48), chr); r.removeFromTop (14);
          pro->button.setBounds (r.removeFromTop (30)); r.removeFromTop (10); cmp->button.setBounds (r.removeFromTop (30)); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), mix); place (r, out); }
    }
private:
    Knob* fat {}, * col {}, * out {}, * mix {}; Combo* chr {}; Toggle* pro {}, * cmp {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* CargaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "CARGA PESADA FT",
        [this] { return currentLatency() > 0 ? T ("LATENCIA ") + juce::String (currentLatency()) + T (" MUESTRAS") : T ("SIN LATENCIA"); },
        std::make_unique<CargaDisplay> (*this), std::make_unique<CargaPanel> (apvts), 1000, 680, 250);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CargaProcessor(); }
#endif
