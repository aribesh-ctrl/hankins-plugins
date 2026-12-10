// ============================================================================
//  Caja Negra, by Hankins Studio
//  Medidor de sonoridad, picos y fase (referencias: iZotope Insight, Youlean
//  Loudness Meter y Voxengo SPAN) con perfiles de entrega y diagnostico.
//  No toca el audio: lo deja pasar tal cual.
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "LoudnessMeter.h"
#include "LoudnessProfiles.h"
#include "Analyzer.h"
#include "BrandUI.h"
#include "HSCommon.h"
#include "PresetBar.h"
#include "PdfWriter.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;
namespace ld = hs::loudness;

namespace ids
{
    static const juce::String profile { "profile" }, resetOnPlay { "reset_on_play" };
}

static const juce::Colour kOk   { 0xff3fae6a };
static const juce::Colour kWarn = theme::bandColour (1);
static const juce::Colour kFail = theme::bandColour (0);
// Piel "registrador de vuelo": la caja "negra" real es naranja internacional con bandas reflectantes
static const juce::Colour kFdr     { 0xffe8590c };   // naranja del registrador
static const juce::Colour kTape    { 0xff111315 };   // fondo de cinta de datos
static const juce::Colour kTapeEdge{ 0xff2a2d30 };

static juce::StringArray profileNames()
{
    juce::StringArray s;
    for (auto& p : ld::profiles()) s.add (p.group + T (" · ") + p.name);
    return s;
}

static juce::AudioProcessorValueTreeState::ParameterLayout torreLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::profile, 1 }, T ("Perfil de medición"), profileNames(), 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::resetOnPlay, 1 }, T ("Reiniciar al reproducir"), true));
    hs::addCommonParameters (l);
    return l;
}

// Un preset por perfil: Destino / grupo / nombre
static std::vector<hs::Preset> torrePresets()
{
    std::vector<hs::Preset> v;
    const auto ps = ld::profiles();
    for (int i = 0; i < (int) ps.size(); ++i)
        v.push_back ({ T ("Destino/") + ps[(size_t) i].group, ps[(size_t) i].name, { { ids::profile, (float) i } } });
    return v;
}

// ----------------------------------------------------------------------------
//  Diagnostico de la mezcla
// ----------------------------------------------------------------------------
struct Finding { ld::Status status; juce::String text; };

static juce::String num (double x, int d = 1) { return heq::theme::num (x, d); }

static std::vector<Finding> diagnose (const hs::meter::LoudnessMeter& m)
{
    std::vector<Finding> f;
    const double secs = m.measuredSeconds.load();
    if (secs < 5.0)
        return { { ld::Status::Warning, T ("Reproduce al menos 5 segundos para tener un diagnóstico") } };

    const double corr = m.averageCorrelation.load(), low = m.lowCorrelation.load();
    const double tp = m.truePeakMax.load(), integ = m.integrated.load(), lra = m.lra.load();
    const double bal = m.balanceDb.load(), dc = m.dcOffset.load();

    if (corr < 0.0)
        f.push_back ({ ld::Status::Fail, T ("Problema de fase: correlación media ") + num (corr, 2) + T (". Revisa polaridades, micros y efectos estéreo; en mono se perderá parte de la mezcla") });
    else if (corr < 0.3)
        f.push_back ({ ld::Status::Warning, T ("Imagen muy ancha (correlación ") + num (corr, 2) + T ("): comprueba la mezcla en mono") });
    if (low < 0.7)
        f.push_back ({ ld::Status::Warning, T ("Graves por debajo de 150 Hz poco centrados (correlación ") + num (low, 2) + T ("): conviene dejarlos en mono") });

    if (tp > 0.0)
        f.push_back ({ ld::Status::Fail, T ("Overs entre muestras: true peak +") + num (tp) + T (" dBTP. Puede distorsionar al convertir a MP3 o AAC") });
    else if (tp > -1.0)
        f.push_back ({ ld::Status::Warning, T ("True peak de ") + num (tp) + T (" dBTP: poco margen para la codificación") });

    if (integ > -70.0)
    {
        const double plr = tp - integ;
        if (plr < 7.0)
            f.push_back ({ ld::Status::Warning, T ("Muy comprimido (PLR ") + num (plr) + T (" dB): los transitorios pierden impacto") });
        else if (plr > 18.0)
            f.push_back ({ ld::Status::Ok, T ("Muy dinámico (PLR ") + num (plr) + T (" dB): bien para cine o clásica; en streaming sonará más bajo que otros temas") });
    }
    if (lra > 15.0)
        f.push_back ({ ld::Status::Warning, T ("Rango de sonoridad amplio (") + num (lra) + T (" LU): en el móvil o en el coche se perderán las partes suaves") });
    else if (lra < 3.0 && secs > 30.0)
        f.push_back ({ ld::Status::Ok, T ("Sonoridad muy constante (") + num (lra) + " LU)" });

    if (std::abs (bal) > 1.5)
        f.push_back ({ ld::Status::Warning, T ("Mezcla descompensada hacia la ") + (bal > 0 ? T ("izquierda") : T ("derecha")) + " (" + num (std::abs (bal)) + " dB)" });
    if (std::abs (dc) > 0.002)
        f.push_back ({ ld::Status::Warning, T ("Hay continua (DC) en la señal: conviene un filtro de graves muy suave") });

    if (f.empty())
        f.push_back ({ ld::Status::Ok, T ("Sin problemas detectados") });
    return f;
}

// Veredicto para un perfil, con los casos que esta beta aun no mide
static ld::Verdict verdictFor (const ld::Profile& p, const hs::meter::LoudnessMeter& m)
{
    if (m.measuredSeconds.load() < 3.0)
    {
        ld::Verdict v;
        v.overall = ld::Status::Warning;
        v.lines.add (T ("Esperando señal..."));
        return v;
    }
    if (p.gate == ld::Gate::LeqM)
    {
        ld::Verdict v;
        v.overall = ld::Status::Warning;
        v.lines.add (T ("Este perfil se mide en Leq(m) con la sala calibrada: la medida llegará en una próxima beta"));
        v.lines.add (T ("Mientras tanto, la integrada es ") + num (m.integrated.load()) + " LUFS");
        return v;
    }
    ld::Measurement me;
    me.integrated = m.integrated.load();
    me.truePeak = m.truePeakMax.load();
    me.maxShortTerm = m.maxShortTerm.load();
    me.lra = m.lra.load();
    auto v = ld::evaluate (p, me);
    if (p.gate == ld::Gate::Dialogue)
        v.lines.add (T ("Aproximación: mide el programa completo (la puerta de diálogo llegará más adelante)"));
    return v;
}

// ----------------------------------------------------------------------------
//  Lista de comprobaciones de entrega (se muestra al terminar la reproduccion)
//  e informe corto de fase y compatibilidad. Todo sale de las medidas reales;
//  lo que el perfil no exige no se comprueba.
// ----------------------------------------------------------------------------
struct Check { ld::Status status; juce::String label, value; };

// Perdida de nivel al sumar a mono frente a una senal centrada, a partir de la correlacion:
// con L y R de igual nivel, la potencia de (L+R)/2 es (1+r)/2 de la de un canal.
static double monoLossDb (double corr) { return -10.0 * std::log10 (std::max (1.0e-4, (1.0 + corr) * 0.5)); }

static double timeOutOfPhasePercent (const hs::meter::LoudnessMeter& m)
{
    const int count = m.histCount.load(), w = m.histWrite.load(), N = hs::meter::LoudnessMeter::historySize;
    if (count <= 0) return 0.0;
    int neg = 0;
    for (int i = 0; i < count; ++i) if (m.historyCorr[(size_t) ((w - count + i + N) % N)].load() < 0.0f) ++neg;
    return 100.0 * neg / count;
}

static std::vector<Check> deliveryChecklist (const ld::Profile& p, const hs::meter::LoudnessMeter& m)
{
    using S = ld::Status;
    std::vector<Check> c;
    const double integ = m.integrated.load(), tp = m.truePeakMax.load(), corr = m.averageCorrelation.load(),
                 low = m.lowCorrelation.load(), bal = m.balanceDb.load(), dc = m.dcOffset.load();

    if (p.gate == ld::Gate::LeqM)
        c.push_back ({ S::Warning, T ("Nivel Leq(m) de sala"), T ("no se mide en esta beta") });
    else
    {
        const double diff = integ - p.target;
        const bool range = p.tolLow < 50.0;
        const bool ok = range ? (diff <= p.tolHigh && diff >= -p.tolLow) : diff <= p.tolHigh;
        const auto want = range ? num (p.target) + T (" ±") + num (p.tolHigh) : T ("≤ ") + num (p.target + p.tolHigh);
        c.push_back ({ ok ? S::Ok : (p.kind == ld::Kind::Delivery ? S::Fail : S::Warning), T ("Sonoridad integrada (") + want + " LUFS)", num (integ) + " LUFS" });
    }
    double tpLimit = p.maxTruePeak;
    if (p.maxTruePeakIfLoud && integ > p.target) tpLimit = *p.maxTruePeakIfLoud;
    c.push_back ({ tp <= tpLimit ? S::Ok : (p.kind == ld::Kind::Delivery ? S::Fail : S::Warning), T ("True peak ≤ ") + num (tpLimit) + " dBTP", num (tp) + " dBTP" });
    if (p.maxShortTerm)
        c.push_back ({ m.maxShortTerm.load() <= *p.maxShortTerm ? S::Ok : S::Fail, T ("Corto plazo ≤ ") + num (*p.maxShortTerm) + " LUFS", num (m.maxShortTerm.load()) + " LUFS" });
    if (p.maxLRA)
        c.push_back ({ m.lra.load() <= *p.maxLRA ? S::Ok : S::Warning, T ("Rango de sonoridad ≤ ") + num (*p.maxLRA) + " LU", num (m.lra.load()) + " LU" });
    c.push_back ({ corr >= 0.3 ? S::Ok : (corr >= 0.0 ? S::Warning : S::Fail), T ("Fase: correlación media ≥ 0"), num (corr, 2) });
    c.push_back ({ low >= 0.7 ? S::Ok : (low >= 0.3 ? S::Warning : S::Fail), T ("Graves centrados (< 150 Hz)"), num (low, 2) });
    const double loss = monoLossDb (corr);
    c.push_back ({ loss <= 3.0 ? S::Ok : (loss <= 6.0 ? S::Warning : S::Fail), T ("Compatible en mono (pérdida ≤ 3 dB)"), (loss < 0.05 ? juce::String ("0,0") : "-" + num (loss)) + " dB" });
    c.push_back ({ std::abs (bal) <= 1.5 ? S::Ok : S::Warning, T ("Balance L/R (≤ 1,5 dB)"), num (bal) + " dB" });
    c.push_back ({ std::abs (dc) <= 0.002 ? S::Ok : S::Warning, T ("Sin continua (DC)"), std::abs (dc) <= 0.002 ? T ("no") : T ("sí") });
    return c;
}

// Informe corto de fase: frases cortas, de lo mas grave a lo informativo
static std::vector<Finding> phaseReport (const hs::meter::LoudnessMeter& m)
{
    using S = ld::Status;
    std::vector<Finding> f;
    const double corr = m.averageCorrelation.load(), low = m.lowCorrelation.load();
    const double bands[] { m.bandCorr[0].load(), m.bandCorr[1].load(), m.bandCorr[2].load() };
    const double outPct = timeOutOfPhasePercent (m), loss = monoLossDb (corr);

    if (corr < 0.0)
        f.push_back ({ S::Fail, T ("Polaridad o fase invertida en buena parte de la mezcla: en mono desaparecerá lo que está en contrafase") });
    if (outPct > 5.0)
        f.push_back ({ outPct > 20.0 ? S::Fail : S::Warning, num (outPct, 0) + T (" % del tiempo (últimos 2 min) con correlación negativa") });
    const char* bandName[] { "Graves (< 250 Hz)", "Medios", "Agudos (> 4 kHz)" };
    const char* bandWhy[] { ": micros de bombo/bajo en contrafase o graves con efecto estéreo",
                            ": revisa micros de pareja, dobles de guitarra o voces con retardo",
                            ": suele ser reverb, chorus o ensanchador estéreo" };
    for (int b = 0; b < 3; ++b)
        if (bands[b] < 0.0)
            f.push_back ({ b == 0 ? S::Fail : S::Warning, T (bandName[b]) + T (" en contrafase (") + num (bands[b], 2) + ")" + T (bandWhy[b]) });
    if (low < 0.7)
        f.push_back ({ S::Warning, T ("Vinilo: graves poco centrados (") + num (low, 2) + T ("); el corte del surco pide graves en mono") });
    if (loss > 3.0)
        f.push_back ({ loss > 6.0 ? S::Fail : S::Warning, T ("Móvil, altavoz bluetooth, radio o TV en mono: el nivel baja unos ") + num (loss) + " dB" });
    if (f.empty())
        f.push_back ({ S::Ok, T ("Sin problemas de fase: suena igual de sólida en mono (pérdida ") + num (loss) + " dB)" });
    return f;
}

// ============================================================================
class TorreProcessor : public juce::AudioProcessor
{
public:
    TorreProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "Torre", torreLayout())
    {
        presets = std::make_unique<hs::PresetManager> (*this, torrePresets(), "Caja Negra");
       #ifndef HS_TORRE_IN_BANK
        heq::theme::themePref() = { "tema_caja_negra", 1 };   // Caja Negra: piel negra de serie y tema propio
       #endif
    }

    void prepareToPlay (double sr, int bs) override
    {
        fs.store (sr);
        meter.prepare (sr);
        mono.assign ((size_t) juce::jmax (bs, 512), 0.0f);
        output.prepare (sr, juce::jmax (bs, 512), juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels())));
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

        // Reiniciar la medida al empezar a reproducir
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                const bool playing = pos->getIsPlaying();
                if (playing && ! wasPlaying && apvts.getRawParameterValue (ids::resetOnPlay)->load() > 0.5f)
                    meter.requestReset();
                if (playing && ! wasPlaying) { stoppedAfterPlay = false; playStarts.fetch_add (1); }
                if (! playing && wasPlaying) stoppedAfterPlay = true;
                wasPlaying = playing;
            }

        const int n = buffer.getNumSamples();
        const float* l = buffer.getReadPointer (0);
        const float* r = nCh > 1 ? buffer.getReadPointer (1) : nullptr;
        meter.process (l, r, n);
        {
            // Silencio (menos de -80 dBFS): sirve para saber que la reproduccion ha terminado
            float pk = 0;
            for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (l[i]), r != nullptr ? std::abs (r[i]) : 0.0f));
            silentSeconds = pk < 1.0e-4f ? silentSeconds.load() + n / fs.load() : 0.0;
        }
        fifoL.push (l, n);
        fifoR.push (r != nullptr ? r : l, n);

        // El medidor no cambia el audio; la etapa comun da bypass y medidores IN/OUT
        output.process (buffer, nCh, flag (hs::cid::bypass), false, false, [] (juce::AudioBuffer<float>&) {});
    }

    bool flag (const juce::String& id) const { return apvts.getRawParameterValue (id)->load() > 0.5f; }

    const ld::Profile profile() const
    {
        const auto ps = ld::profiles();
        return ps[(size_t) juce::jlimit (0, (int) ps.size() - 1, juce::roundToInt (apvts.getRawParameterValue (ids::profile)->load()))];
    }

    // Informe de texto con todas las medidas y todos los perfiles
    juce::String report() const
    {
        auto& m = meter;
        juce::String s;
        s << T ("CAJA NEGRA · HANKINS STUDIO\n")
          << T ("Informe de medida · ") << juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M") << "\n"
          << T ("Duración medida: ") << num (m.measuredSeconds.load()) << " s\n\n"
          << T ("MEDIDAS (ITU-R BS.1770-4 / EBU R128)\n")
          << T ("  Sonoridad integrada:        ") << num (m.integrated.load()) << " LUFS\n"
          << T ("  Rango de sonoridad (LRA):   ") << num (m.lra.load()) << " LU\n"
          << T ("  Máx. corto plazo:           ") << num (m.maxShortTerm.load()) << " LUFS\n"
          << T ("  Máx. momentánea:            ") << num (m.maxMomentary.load()) << " LUFS\n"
          << T ("  True peak máximo:           ") << num (m.truePeakMax.load()) << " dBTP\n"
          << T ("  Pico de muestra máximo:     ") << num (m.samplePeakMax.load()) << " dBFS\n"
          << T ("  PLR (pico / sonoridad):     ") << num (m.truePeakMax.load() - m.integrated.load()) << " dB\n"
          << T ("  Correlación media:          ") << num (m.averageCorrelation.load(), 2) << "\n"
          << T ("  Correlación de graves:      ") << num (m.lowCorrelation.load(), 2) << "\n"
          << T ("  Balance L/R:                ") << num (m.balanceDb.load()) << " dB\n\n";

        s << T ("DIAGNÓSTICO\n");
        for (auto& f : diagnose (m)) s << "  " << mark (f.status) << " " << f.text << "\n";

        s << T ("\nCOMPROBACIONES DEL PERFIL ELEGIDO (") << profile().name << ")\n";
        for (auto& c : deliveryChecklist (profile(), m)) s << "  " << mark (c.status) << " " << c.label << ": " << c.value << "\n";
        s << T ("\nFASE Y COMPATIBILIDAD\n");
        for (auto& f : phaseReport (m)) s << "  " << mark (f.status) << " " << f.text << "\n";

        s << T ("\nPERFILES DE ENTREGA\n");
        for (auto& p : ld::profiles())
        {
            const auto v = verdictFor (p, m);
            s << "  " << mark (v.overall) << " " << p.group << T (" · ") << p.name << "\n";
            for (auto& line : v.lines) s << "      " << line << "\n";
        }
        s << T ("\nNota: las normas de las plataformas cambian; revisa sus especificaciones antes de cada entrega.\n");
        return s;
    }

    // Informe en PDF para entregar al cliente: cabecera con el sello, medidas
    // principales en tarjetas, diagnostico y veredicto de cada plataforma.
    juce::MemoryBlock reportPdf (const juce::String& title = {}) const
    {
        namespace pdf = hs::pdf;
        auto& m = meter;
        pdf::Document d;
        const auto navy = pdf::rgb (theme::navy), paper = pdf::rgb (theme::paper), ink = pdf::rgb (juce::Colour (0xff1d2a36)),
                   grey = pdf::rgb (juce::Colour (0xff7d8791)), rule = pdf::rgb (juce::Colour (0xffd9d2c3));
        auto stCol = [] (ld::Status st) { return pdf::rgb (st == ld::Status::Ok ? kOk : st == ld::Status::Warning ? kWarn : kFail); };
        auto up = [] (juce::String t)   // mayusculas con acentos
        {
            t = t.toUpperCase();
            const char* lo[] { "á", "é", "í", "ó", "ú", "ñ", "ü" }; const char* hi[] { "Á", "É", "Í", "Ó", "Ú", "Ñ", "Ü" };
            for (int k = 0; k < 7; ++k) t = t.replace (juce::String::fromUTF8 (lo[k]), juce::String::fromUTF8 (hi[k]));
            return t;
        };
        auto stTxt = [] (ld::Status st) { return st == ld::Status::Ok ? T ("Cumple") : st == ld::Status::Warning ? T ("Revisar") : T ("No cumple"); };
        const float L = 44, R = pdf::Document::W - 44;
        int page = 0;
        auto footer = [&]
        {
            ++page;
            d.line (L, 812, R, 812, rule);
            d.text (L, 826, 7.5f, true, grey, T ("HANKINS STUDIO  ·  BENIFARAIG, VALENCIA  ·  WWW.HANKINSSTUDIO.COM"), 0.6f);
            const auto pg = T ("Página ") + juce::String (page);
            d.text (R - pdf::Document::width (pg, 7.5f, false), 826, 7.5f, false, grey, pg);
        };
        auto header = [&] (bool first)
        {
            d.newPage();
            d.rect (0, 0, pdf::Document::W, first ? 118 : 54, navy);
            if (first)
            {
                // sello en crema sobre el marino
                static const juce::Image logo = [] {
                    auto src = theme::logoBadge (false);
                    juce::Image im (juce::Image::RGB, 220, 220, true);
                    juce::Graphics g (im); g.fillAll (theme::navy);
                    g.setColour (theme::paper); g.drawImage (src, juce::Rectangle<float> (0, 0, 220, 220), juce::RectanglePlacement::centred, true);
                    return im; }();
                d.image (logo, L - 6, 20, 78, 78);
                d.text (L + 86, 52, 22, true, paper, T ("CAJA NEGRA"), 2.2f);
                d.text (L + 88, 72, 8.5f, true, paper, T ("INFORME DE SONORIDAD  ·  BY ALEX HANKINS"), 1.6f);
                const auto when = juce::Time::getCurrentTime().formatted ("%d/%m/%Y  %H:%M");
                d.text (L + 88, 92, 9, false, paper, (title.isNotEmpty() ? title + T ("  ·  ") : juce::String()) + when);
            }
            else d.text (L, 34, 11, true, paper, T ("CAJA NEGRA  ·  INFORME"), 1.6f);
        };
        auto section = [&] (float y, const juce::String& t)
        {
            d.text (L, y, 9, true, navy, up (t), 1.8f);
            d.line (L, y + 6, R, y + 6, rule, 0.8f);
            return y + 24;
        };

        header (true);
        float y = 150;
        // Tarjetas: integrada, true peak, rango, PLR
        const auto& prof = profile();
        const auto v = verdictFor (prof, m);
        {
            struct Card { juce::String label, value, unit; };
            const Card cards[] { { T ("Sonoridad integrada"), num (m.integrated.load()), "LUFS" },
                                 { T ("True peak máximo"), num (m.truePeakMax.load()), "dBTP" },
                                 { T ("Rango de sonoridad"), num (m.lra.load()), "LU" },
                                 { T ("PLR"), num (m.truePeakMax.load() - m.integrated.load()), "dB" } };
            const float cw = (R - L - 3 * 10) / 4;
            for (int i = 0; i < 4; ++i)
            {
                const float x = L + i * (cw + 10);
                d.rect (x, y, cw, 74, paper);
                d.rect (x, y, 3, 74, i == 0 ? stCol (v.overall) : navy);
                d.text (x + 12, y + 20, 7.5f, true, grey, up (cards[i].label), 0.8f);
                d.text (x + 12, y + 52, 24, true, ink, cards[i].value);
                d.text (x + 14 + pdf::Document::width (cards[i].value, 24, true), y + 52, 9, true, grey, cards[i].unit);
            }
            y += 96;
        }
        // Veredicto del perfil elegido
        d.circle (L + 6, y - 3, 5, stCol (v.overall));
        d.text (L + 18, y, 12, true, ink, prof.group + T (" · ") + prof.name + T (":  ") + stTxt (v.overall));
        y += 16;
        for (auto& line : v.lines) { d.text (L + 18, y, 9, false, grey, line); y += 13; }
        y += 14;

        y = section (y, T ("Medidas (ITU-R BS.1770-4 / EBU R128)"));
        {
            const std::pair<juce::String, juce::String> rows[] {
                { T ("Duración medida"), num (m.measuredSeconds.load()) + " s" },
                { T ("Máximo de corto plazo"), num (m.maxShortTerm.load()) + " LUFS" },
                { T ("Máximo momentáneo"), num (m.maxMomentary.load()) + " LUFS" },
                { T ("Pico de muestra máximo"), num (m.samplePeakMax.load()) + " dBFS" },
                { T ("Correlación media"), num (m.averageCorrelation.load(), 2) },
                { T ("Correlación de graves"), num (m.lowCorrelation.load(), 2) },
                { T ("Balance izquierda / derecha"), num (m.balanceDb.load()) + " dB" } };
            for (int i = 0; i < 7; ++i)
            {
                const float x = i % 2 == 0 ? L : (L + R) * 0.5f + 10, yy = y + (i / 2) * 18;
                d.text (x, yy, 9.5f, false, grey, rows[i].first);
                d.text (x + 230 - pdf::Document::width (rows[i].second, 9.5f, true) - (i % 2 == 0 ? 20 : 0), yy, 9.5f, true, ink, rows[i].second);
            }
            y += 4 * 18 + 14;
        }

        y = section (y, T ("Diagnóstico de la mezcla"));
        for (auto& f : diagnose (m))
        {
            d.circle (L + 5, y - 3, 3.5f, stCol (f.status));
            d.text (L + 16, y, 9.5f, false, ink, f.text);
            y += 15;
        }
        y += 12;

        y = section (y, T ("Comprobaciones de entrega · ") + prof.name);
        for (auto& c : deliveryChecklist (prof, m))
        {
            d.circle (L + 5, y - 3, 3.5f, stCol (c.status));
            d.text (L + 16, y, 9.5f, false, ink, c.label);
            d.text (R - pdf::Document::width (c.value, 9.5f, true), y, 9.5f, true, stCol (c.status), c.value);
            y += 15;
        }
        y += 12;
        if (y + 90 > 790) { footer(); header (false); y = 90; }
        y = section (y, T ("Fase y compatibilidad"));
        for (auto& f : phaseReport (m))
        {
            d.circle (L + 5, y - 3, 3.5f, stCol (f.status));
            d.text (L + 16, y, 9.5f, false, ink, f.text);
            y += 15;
        }
        y += 12;
        if (y + 60 > 790) { footer(); header (false); y = 90; }

        y = section (y, T ("Plataformas de entrega"));
        for (auto& p : ld::profiles())
        {
            const auto pv = verdictFor (p, m);
            const float need = 16.0f + 12.0f * (float) pv.lines.size();
            if (y + need > 790) { footer(); header (false); y = 90; y = section (y, T ("Plataformas de entrega (sigue)")); }
            d.circle (L + 5, y - 3, 3.5f, stCol (pv.overall));
            d.text (L + 16, y, 9.5f, true, ink, p.group + T (" · ") + p.name);
            d.text (R - pdf::Document::width (stTxt (pv.overall), 9, true), y, 9, true, stCol (pv.overall), stTxt (pv.overall));
            y += 13;
            for (auto& line : pv.lines) { d.text (L + 16, y, 8.5f, false, grey, line); y += 12; }
            y += 5;
        }
        if (y + 30 > 790) { footer(); header (false); y = 90; }
        d.text (L, y + 10, 8, false, grey, T ("Las normas de las plataformas cambian: revisa sus especificaciones antes de cada entrega."));
        footer();
        return d.build();
    }

    static juce::String mark (ld::Status st) { return st == ld::Status::Ok ? "[OK]" : st == ld::Status::Warning ? "[!] " : "[X] "; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Caja Negra"; }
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
    }

    juce::AudioProcessorValueTreeState apvts;
    hs::meter::LoudnessMeter meter;
    AnalyzerFifo fifoL, fifoR;   // para el espectro (L y R; la interfaz calcula M/S)
    std::atomic<double> fs { 48000.0 };
    hs::OutputStage output;
    std::unique_ptr<hs::PresetManager> presets;

    // Fin de la reproduccion (para la lista de comprobaciones)
    std::atomic<bool> stoppedAfterPlay { false };
    std::atomic<int> playStarts { 0 };
    std::atomic<double> silentSeconds { 0.0 };

private:
    std::vector<float> mono;
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TorreProcessor)
};

// ============================================================================
//  Interfaz
// ============================================================================
class TorreEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TorreEditor (TorreProcessor& p) : AudioProcessorEditor (&p), proc (p)
    {
        setLookAndFeel (&lnf);
        presetBar = std::make_unique<hs::PresetBar> (p.apvts, *p.presets, p.output, *this);
        presetBar->setProcessingButtonsVisible (false);
        addAndMakeVisible (*presetBar);

        profileBox.addItemList (profileNames(), 1);
        profileBox.setTooltip (T ("Destino de la mezcla: el veredicto compara la medida con su norma"));
        addAndMakeVisible (profileBox);
        profileAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ids::profile, profileBox);

        resetButton.setTooltip (T ("Empieza la medida de cero"));
        resetButton.onClick = [this] { proc.meter.requestReset(); };
        exportButton.setTooltip (T ("Guarda un informe en PDF con el sello del estudio, para entregar con el máster: medidas, diagnóstico y veredicto de cada plataforma"));
        exportButton.onClick = [this] { exportReport(); };
        autoResetButton.setTooltip (T ("Reinicia la medida cada vez que el DAW empieza a reproducir"));
        autoResetButton.setColour (juce::ToggleButton::tickColourId, theme::fg());
        autoResetAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ids::resetOnPlay, autoResetButton);
        for (auto* b : { &resetButton, &exportButton })
        {
            b->setColour (juce::TextButton::buttonColourId, theme::paper);
            b->setColour (juce::TextButton::textColourOffId, theme::fg());
        }
        for (auto* c : std::initializer_list<juce::Component*> { &resetButton, &exportButton, &autoResetButton }) addAndMakeVisible (c);

        fftData.assign ((size_t) fftSize * 2, 0.0f);
        for (auto* h : { &histL, &histR, &histM, &histS }) h->assign ((size_t) fftSize, 0.0f);
        for (auto* sp : { &spectrum, &specA, &specB, &peakSpec }) sp->assign ((size_t) fftSize / 2 + 1, -120.0f);
        avgPower.assign ((size_t) fftSize / 2 + 1, 0.0);
        scratch.assign ((size_t) AnalyzerFifo::size, 0.0f);
        scratchR.assign ((size_t) AnalyzerFifo::size, 0.0f);

        // Selectores de vista (se guardan con la sesion, no los cambian los presets)
        auto& st = p.apvts.state;
        auto setupBox = [&] (juce::ComboBox& b, juce::StringArray items, const char* key, int def, const char* tip)
        {
            b.addItemList (items, 1);
            b.setSelectedItemIndex ((int) st.getProperty (key, def), juce::dontSendNotification);
            b.onChange = [&b, &st, key, this] { st.setProperty (key, b.getSelectedItemIndex(), nullptr); spectrogramDirty = true; repaint(); };
            b.setTooltip (T (tip));
            addAndMakeVisible (b);
        };
        setupBox (specModeBox, { T ("Curva"), T ("Espectrograma"), T ("Tercios de octava") }, "spec_mode", 0, "Forma de ver el espectro");
        setupBox (specChanBox, { T ("Mezcla"), "L / R", "M / S" }, "spec_chan", 0, "Mezcla completa, izquierda y derecha, o centro y lados superpuestos (modo curva)");
        setupBox (specTiltBox, { "0 dB/oct", "3 dB/oct", "4,5 dB/oct" }, "spec_tilt", 2, "Inclinación: 0 = plano, 3 = el ruido rosa sale plano, 4,5 = referencia de mezcla moderna");
        setupBox (phaseViewBox, { T ("Goniómetro (puntos)"), T ("Lissajous (trazo)"), T ("Polar"), T ("Correlación por bandas"), T ("Historial de correlación") },
                  "phase_view", 0, "Forma de ver la fase y la imagen estéreo");
        holdButton.setToggleState ((bool) st.getProperty ("spec_hold", true), juce::dontSendNotification);
        holdButton.onClick = [this] { proc.apvts.state.setProperty ("spec_hold", holdButton.getToggleState(), nullptr); };
        holdButton.setTooltip (T ("Curva de picos máximos y media de todo el tema (se borran al reiniciar la medida)"));
        holdButton.setColour (juce::ToggleButton::tickColourId, theme::fg());
        addAndMakeVisible (holdButton);
        planeImage = theme::plane();

        endReport.painter = [this] (juce::Graphics& g) { paintEndReport (g); };
        endReport.onClick = [this] { endDismissed = true; endReport.setVisible (false); phaseViewBox.setVisible (true); };
        endReport.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addChildComponent (endReport);

        setResizable (true, true);
        setResizeLimits (1120, 700, 1900, 1200);
        setSize (1200, 780);
        sendLookAndFeelChange();
        startTimerHz (20);
    }

    ~TorreEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void resized() override
    {
        auto a = getLocalBounds();
        header = a.removeFromTop (70);
        presetBar->setBounds (a.removeFromTop (40));
        a.removeFromBottom (22);
        a = a.reduced (14, 12);
        left = a.removeFromLeft (300);
        a.removeFromLeft (12);
        right = a.removeFromRight (330);
        a.removeFromRight (12);
        centre = a;
        historyArea = centre.removeFromTop (juce::roundToInt (centre.getHeight() * 0.58f));
        centre.removeFromTop (12);
        spectrumArea = centre;
        {
            auto row = spectrumArea.reduced (10, 6).removeFromTop (24);
            row.removeFromLeft (84);
            const int w = (row.getWidth() - 3 * 6) / 4;
            specModeBox.setBounds (row.removeFromLeft (w + 20)); row.removeFromLeft (6);
            specChanBox.setBounds (row.removeFromLeft (w - 14)); row.removeFromLeft (6);
            specTiltBox.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6);
            holdButton.setBounds (row);
            // El espectrograma se prepara aqui para que vaya acumulando aunque no se este pintando
            auto plot = spectrumArea.reduced (12, 10).withTrimmedTop (30).withTrimmedBottom (14).withTrimmedRight (34);
            if (spectrogram.getWidth() != plot.getWidth() || spectrogram.getHeight() != plot.getHeight())
            {
                spectrogram = juce::Image (juce::Image::RGB, juce::jmax (8, plot.getWidth()), juce::jmax (8, plot.getHeight()), false);
                spectrogram.clear (spectrogram.getBounds(), kTape);
            }
        }

        // Columna izquierda: lecturas arriba, diagnostico abajo, botones al pie
        auto l = left;
        auto buttons = l.removeFromBottom (30);
        resetButton.setBounds (buttons.removeFromLeft (110));
        buttons.removeFromLeft (8);
        autoResetButton.setBounds (buttons);
        l.removeFromBottom (12);
        readoutsArea = l.removeFromTop (juce::roundToInt (l.getHeight() * 0.62f));
        l.removeFromTop (12);
        diagArea = l;

        // Columna derecha: perfil + veredicto, fase, exportar
        auto r = right;
        exportButton.setBounds (r.removeFromBottom (30));
        r.removeFromBottom (12);
        profileArea = r.removeFromTop (juce::roundToInt (r.getHeight() * 0.48f));
        profileBox.setBounds (profileArea.reduced (14, 0).withTrimmedTop (22).withHeight (28));
        r.removeFromTop (12);
        phaseArea = r;
        phaseViewBox.setBounds (phaseArea.reduced (14, 0).withTrimmedTop (16).withHeight (26));
        endReport.setBounds (profileArea.getUnion (phaseArea).withTop (profileArea.getY() - 12));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg());
        ui::paintHeader (g, header, "Caja Negra");
        paintRecorderPlate (g);
        ui::paintFooter (g, getLocalBounds());

        // Texto de la cabecera: tiempo medido y frecuencia
        g.setColour (theme::fg().withAlpha (0.7f));
        g.setFont (theme::font (10.5f, 600, 0.1f));
        g.drawText (T ("MEDIDO ") + timeString (proc.meter.measuredSeconds.load()) + "   ·   " + num (proc.fs.load() / 1000.0) + " kHz",
                    header.reduced (20, 0).withTrimmedRight (250).withTrimmedBottom (8), juce::Justification::centredRight);

        paintReadouts (g);
        paintDiagnosis (g);
        paintHistory (g);
        paintSpectrum (g);
        paintVerdict (g);
        paintPhase (g);
    }

private:
    // Placa naranja del registrador y banda reflectante bajo la cabecera
    void paintRecorderPlate (juce::Graphics& g)
    {
        // banda naranja con dos franjas reflectantes, en lugar de la doble linea de la cabecera
        auto band = juce::Rectangle<int> (0, header.getBottom() - 7, getWidth(), 6);
        g.setColour (theme::bg()); g.fillRect (band.expanded (0, 1));
        g.setColour (kFdr); g.fillRect (band);
        g.setColour (juce::Colour (0xfff4f4f0));
        for (int k = 0; k < 2; ++k) g.fillRect (juce::Rectangle<int> (getWidth() - 220 + k * 34, band.getY(), 20, band.getHeight()));
        // placa con el rotulo, junto al nombre
        g.setFont (theme::font (9.5f, 700, 0.22f));
        const juce::String txt = T ("REGISTRADOR DE VUELO  ·  NO ABRIR");
        const int w = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 28;
        auto plate = juce::Rectangle<int> (330, header.getY() + 24, w, 22);
        g.setColour (kFdr); g.fillRoundedRectangle (plate.toFloat(), 3.0f);
        g.setColour (juce::Colour (0xff121314)); g.drawText (txt, plate, juce::Justification::centred);
    }

    static juce::String timeString (double s)
    {
        const int t = (int) s;
        return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
    }

    static juce::String lufs (double v) { return v <= -99.0 ? juce::String ("-") : num (v); }
    static juce::Colour statusColour (ld::Status s) { return s == ld::Status::Ok ? kOk : (s == ld::Status::Warning ? kWarn : kFail); }

    void card (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent = theme::fg())
    {
        ui::paintGroup (g, r, title, accent == theme::fg() ? kFdr : accent);   // la estrella de cada grupo, en naranja
    }

    // --- Lecturas -------------------------------------------------------------
    void paintReadouts (juce::Graphics& g)
    {
        auto& m = proc.meter;
        card (g, readoutsArea, T ("SONORIDAD"));
        auto r = readoutsArea.reduced (16, 14).withTrimmedTop (6);
        const auto prof = proc.profile();

        // Integrada en grande, coloreada segun el perfil
        const double integ = m.integrated.load();
        const auto v = verdictFor (prof, m);
        auto big = r.removeFromTop (84);
        g.setColour (theme::fg().withAlpha (0.7f));
        g.setFont (theme::font (10.0f, 700, 0.2f));
        g.drawText (T ("INTEGRADA"), big.removeFromTop (14), juce::Justification::centredLeft);
        g.setColour (m.measuredSeconds.load() > 3.0 ? statusColour (v.overall).darker (0.15f) : theme::fg());
        g.setFont (theme::font (48.0f, 700));
        auto numArea = big.removeFromLeft (big.getWidth() - 60);
        g.drawText (lufs (integ), numArea, juce::Justification::centredLeft);
        g.setColour (theme::fg());
        g.setFont (theme::font (14.0f, 700, 0.1f));
        g.drawText ("LUFS", big, juce::Justification::centredLeft);

        auto row2 = r.removeFromTop (58);
        auto half = [&] (juce::Rectangle<int> c, const juce::String& label, const juce::String& value, const juce::String& unit)
        {
            g.setColour (theme::fg().withAlpha (0.7f));
            g.setFont (theme::font (9.5f, 700, 0.18f));
            g.drawText (label, c.removeFromTop (14), juce::Justification::centredLeft);
            g.setColour (theme::fg());
            g.setFont (theme::font (26.0f, 700));
            const int uw = 44;
            g.drawText (value, c.withTrimmedRight (uw), juce::Justification::centredLeft);
            g.setFont (theme::font (11.0f, 700, 0.1f));
            g.drawText (unit, c.removeFromRight (uw), juce::Justification::centredLeft);
        };
        half (row2.removeFromLeft (row2.getWidth() / 2), T ("CORTO PLAZO"), lufs (m.shortTerm.load()), "LUFS");
        half (row2, T ("MOMENTÁNEA"), lufs (m.momentary.load()), "LUFS");
        r.removeFromTop (8);

        const double tp = m.truePeakMax.load();
        struct Line { juce::String label, value; juce::Colour colour; };
        const Line lines[] {
            { T ("RANGO DE SONORIDAD (LRA)"), num (m.lra.load()) + " LU", theme::fg() },
            { T ("TRUE PEAK MÁXIMO"), (tp <= -99 ? juce::String ("-") : num (tp)) + " dBTP", tp > prof.maxTruePeak ? kFail : theme::fg() },
            { T ("PLR (PICO / SONORIDAD)"), integ > -70 ? num (tp - integ) + " dB" : juce::String ("-"), theme::fg() },
            { T ("MÁX. CORTO PLAZO"), lufs (m.maxShortTerm.load()) + " LUFS", theme::fg() },
            { T ("MÁX. MOMENTÁNEA"), lufs (m.maxMomentary.load()) + " LUFS", theme::fg() },
            { T ("PICO DE MUESTRA"), lufs (m.samplePeakMax.load()) + " dBFS", theme::fg() } };
        for (auto& ln : lines)
        {
            auto row = r.removeFromTop (22);
            g.setColour (theme::fg().withAlpha (0.08f));
            g.drawHorizontalLine (row.getBottom() - 1, (float) row.getX(), (float) row.getRight());
            g.setColour (theme::fg().withAlpha (0.75f));
            g.setFont (theme::font (9.5f, 700, 0.12f));
            g.drawText (ln.label, row, juce::Justification::centredLeft);
            g.setColour (ln.colour);
            g.setFont (theme::font (13.0f, 700));
            g.drawText (ln.value, row, juce::Justification::centredRight);
        }
    }

    void paintDiagnosis (juce::Graphics& g)
    {
        card (g, diagArea, T ("DIAGNÓSTICO DE LA MEZCLA"));
        auto r = diagArea.reduced (14, 12).withTrimmedTop (8);
        for (auto& f : diagnose (proc.meter))
        {
            if (r.getHeight() < 16) break;
            juce::AttributedString as;
            as.append (f.text, theme::font (11.0f, 500), theme::fg());
            juce::TextLayout tl;
            tl.createLayout (as, (float) r.getWidth() - 16);
            const int h = juce::jmin (r.getHeight(), (int) std::ceil (tl.getHeight()) + 6);
            auto row = r.removeFromTop (h);
            g.setColour (statusColour (f.status));
            g.fillEllipse ((float) row.getX(), (float) row.getY() + 4, 8, 8);
            tl.draw (g, row.withTrimmedLeft (16).toFloat());
        }
    }

    // --- Historial de sonoridad ----------------------------------------------
    void darkPanel (juce::Graphics& g, juce::Rectangle<int> r)
    {
        // cinta de datos del registrador: fondo casi negro, borde y perforaciones a los lados
        g.setColour (kTape); g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (kTapeEdge); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (kTapeEdge.brighter (0.15f));
        for (int y = r.getY() + 14; y < r.getBottom() - 10; y += 16)
        {
            g.fillRect (r.getX() + 4, y, 4, 6);
            g.fillRect (r.getRight() - 8, y, 4, 6);
        }
    }

    void paintHistory (juce::Graphics& g)
    {
        darkPanel (g, historyArea);
        auto& m = proc.meter;
        const auto prof = proc.profile();
        auto plot = historyArea.reduced (12, 10).withTrimmedTop (16).withTrimmedRight (34).toFloat();
        const bool leq = prof.gate == ld::Gate::LeqM;
        const double top = 0.0, bottom = -48.0;
        auto y = [&] (double v) { return plot.getY() + (float) ((top - v) / (top - bottom)) * plot.getHeight(); };

        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.setColour (theme::paper.withAlpha (0.8f));
        g.drawText (T ("HISTORIAL · 2 MIN"), historyArea.reduced (12, 6).removeFromTop (16), juce::Justification::centredLeft);
        {
            auto legend = historyArea.reduced (12, 6).removeFromTop (16).withTrimmedRight (34);
            g.setFont (theme::font (9.5f, 600, 0.1f));
            g.setColour (kFdr);
            g.drawText (T ("— CORTO PLAZO"), legend.removeFromRight (110), juce::Justification::centredRight);
            g.setColour (theme::paper.withAlpha (0.5f));
            g.drawText (T ("— MOMENTÁNEA"), legend.removeFromRight (110), juce::Justification::centredRight);
        }
        for (int db = 0; db >= -48; db -= 6)
        {
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawHorizontalLine ((int) y (db), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.setFont (theme::font (9.5f, 600));
            g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 4, y (db) - 7, 30, 14), juce::Justification::centredLeft);
        }

        // Objetivo del perfil y tolerancia
        if (! leq && prof.target < 0)
        {
            const float yt = y (prof.target);
            const float y1 = y (prof.target + std::min (prof.tolHigh, 10.0)), y2 = y (prof.target - std::min (prof.tolLow, 10.0));
            g.setColour (kOk.withAlpha (0.12f));
            g.fillRect (juce::Rectangle<float> (plot.getX(), y1, plot.getWidth(), y2 - y1));
            g.setColour (kOk.withAlpha (0.8f));
            const float dashes[] { 6.0f, 4.0f };
            g.drawDashedLine ({ plot.getX(), yt, plot.getRight(), yt }, dashes, 2, 1.2f);
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.drawText (T ("OBJETIVO ") + num (prof.target), juce::Rectangle<float> (plot.getX() + 6, yt - 16, 140, 14), juce::Justification::centredLeft);
        }

        const int count = m.histCount.load(), w = m.histWrite.load();
        auto drawSeries = [&] (const std::array<std::atomic<float>, hs::meter::LoudnessMeter::historySize>& s, juce::Colour c, float thick)
        {
            juce::Path p;
            bool started = false;
            const int N = hs::meter::LoudnessMeter::historySize;
            for (int i = 0; i < count; ++i)
            {
                const int idx = (w - count + i + N) % N;
                const double v = s[(size_t) idx].load();
                const float x = plot.getRight() - (float) (count - 1 - i) / (N - 1) * plot.getWidth();
                if (v < bottom - 5) { started = false; continue; }
                const float yy = y (juce::jlimit (bottom, top, v));
                if (! started) { p.startNewSubPath (x, yy); started = true; } else p.lineTo (x, yy);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (thick));
        };
        drawSeries (m.historyM, theme::paper.withAlpha (0.4f), 1.0f);
        drawSeries (m.historyS, kFdr, 2.2f);   // la traza del registrador, en naranja

        // Integrada
        const double integ = m.integrated.load();
        if (integ > bottom)
        {
            g.setColour (theme::paper);
            g.drawHorizontalLine ((int) y (integ), plot.getX(), plot.getRight());
            g.setFont (theme::font (9.5f, 700, 0.1f));
            g.drawText (T ("INTEGRADA ") + num (integ), juce::Rectangle<float> (plot.getRight() - 150, y (integ) + 2, 146, 14), juce::Justification::centredRight);
        }
    }

    // --- Espectro ---------------------------------------------------------------
    //  Modos: curva, espectrograma y tercios de octava. Canales: mezcla, L/R o
    //  M/S superpuestos. Pico retenido y media de todo el tema. Inclinacion
    //  0 / 3 / 4,5 dB/oct.
    int specMode() const  { return juce::jlimit (0, 2, (int) proc.apvts.state.getProperty ("spec_mode", 0)); }
    int specChan() const  { return (int) proc.apvts.state.getProperty ("spec_chan", 0); }
    int specTilt() const  { return (int) proc.apvts.state.getProperty ("spec_tilt", 2); }
    bool specHold() const { return (bool) proc.apvts.state.getProperty ("spec_hold", true); }
    int phaseView() const { return (int) proc.apvts.state.getProperty ("phase_view", 0); }
    double tiltDb() const { const double t[] { 0.0, 3.0, 4.5 }; return t[juce::jlimit (0, 2, specTilt())]; }

    void computeSpectrum (const std::vector<float>& timeData, std::vector<float>& out, bool smooth)
    {
        for (int i = 0; i < fftSize; ++i) fftData[(size_t) i] = timeData[(size_t) ((histPos + i) % fftSize)];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        const float norm = 2.0f / (fftSize * 0.5f);
        for (int b = 0; b <= fftSize / 2; ++b)
        {
            const float db = juce::Decibels::gainToDecibels (fftData[(size_t) b] * norm, -120.0f);
            out[(size_t) b] = (! smooth || db > out[(size_t) b]) ? db : out[(size_t) b] * 0.85f + db * 0.15f;
        }
    }

    void updateSpectrum()
    {
        const int got = proc.fifoL.pull (scratch.data(), (int) scratch.size());
        const int gotR = proc.fifoR.pull (scratchR.data(), (int) scratchR.size());
        const int n = juce::jmin (got, gotR);
        for (int i = 0; i < n; ++i)
        {
            const float L = scratch[(size_t) i], R = scratchR[(size_t) i];
            histL[(size_t) histPos] = L; histR[(size_t) histPos] = R;
            histM[(size_t) histPos] = 0.5f * (L + R); histS[(size_t) histPos] = 0.5f * (L - R);
            histPos = (histPos + 1) % fftSize;
        }
        if (n == 0) return;

        if (proc.meter.resetCount.load() != lastReset)
        {
            lastReset = proc.meter.resetCount.load();
            std::fill (peakSpec.begin(), peakSpec.end(), -120.0f);
            std::fill (avgPower.begin(), avgPower.end(), 0.0);
            avgFrames = 0;
            spectrogram.clear (spectrogram.getBounds(), kTape);
        }

        computeSpectrum (histM, spectrum, true);
        const int ch = specChan();
        if (ch == 1) { computeSpectrum (histL, specA, true); computeSpectrum (histR, specB, true); }
        if (ch == 2) { computeSpectrum (histM, specA, true); computeSpectrum (histS, specB, true); }

        for (int b = 0; b <= fftSize / 2; ++b)
        {
            peakSpec[(size_t) b] = std::max (peakSpec[(size_t) b], spectrum[(size_t) b]);
            avgPower[(size_t) b] += std::pow (10.0, spectrum[(size_t) b] / 10.0);
        }
        ++avgFrames;

        if (specMode() == 1) pushSpectrogramColumn();
    }

    float tilted (const std::vector<float>& s, double f) const
    {
        const double bin = f * fftSize / proc.fs.load();
        const int b0 = juce::jlimit (0, fftSize / 2, (int) bin), b1 = juce::jlimit (0, fftSize / 2, (int) (bin * 1.06) + 1);
        float v = -120.0f;
        for (int b = b0; b <= b1; ++b) v = std::max (v, s[(size_t) b]);
        return v + (float) (tiltDb() * std::log2 (f / 1000.0));
    }

    float tiltedAvg (double f) const
    {
        if (avgFrames == 0) return -120.0f;
        const double bin = f * fftSize / proc.fs.load();
        const int b0 = juce::jlimit (0, fftSize / 2, (int) bin), b1 = juce::jlimit (0, fftSize / 2, (int) (bin * 1.06) + 1);
        double p = 0;
        for (int b = b0; b <= b1; ++b) p = std::max (p, avgPower[(size_t) b] / avgFrames);
        return (float) (10.0 * std::log10 (std::max (p, 1e-12)) + tiltDb() * std::log2 (f / 1000.0));
    }

    static juce::Colour heat (float t)   // 0..1 -> azul marino, cian, amarillo, blanco
    {
        t = juce::jlimit (0.0f, 1.0f, t);
        const juce::Colour stops[] { theme::navyDeep, juce::Colour (0xff1f5f8b), theme::bandColour (4), theme::bandColour (2), juce::Colours::white };
        const float x = t * 4.0f;
        const int i = juce::jmin (3, (int) x);
        return stops[i].interpolatedWith (stops[i + 1], x - (float) i);
    }

    void pushSpectrogramColumn()
    {
        if (! spectrogram.isValid()) return;
        const int W = spectrogram.getWidth(), H = spectrogram.getHeight();
        spectrogram.moveImageSection (0, 0, 1, 0, W - 1, H);
        for (int yy = 0; yy < H; ++yy)
        {
            const double f = 20.0 * std::pow (1000.0, 1.0 - (double) yy / (H - 1));
            const float v = tilted (spectrum, f);
            spectrogram.setPixelAt (W - 1, yy, heat ((v + 90.0f) / 80.0f));
        }
    }

    void paintSpectrum (juce::Graphics& g)
    {
        darkPanel (g, spectrumArea);
        auto plot = spectrumArea.reduced (12, 10).withTrimmedTop (30).withTrimmedBottom (14).withTrimmedRight (34).toFloat();
        specPlot = plot.toNearestInt();
        g.setFont (theme::font (10.0f, 700, 0.18f));
        g.setColour (theme::paper.withAlpha (0.8f));
        g.drawText (T ("ESPECTRO"), spectrumArea.reduced (12, 8).removeFromTop (20), juce::Justification::centredLeft);

        const int mode = specMode();
        auto x = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        const float top = 0.0f, bottom = -80.0f;
        auto y = [&] (float db) { return plot.getY() + (top - db) / (top - bottom) * plot.getHeight(); };
        g.setFont (theme::font (9.5f, 600));

        if (mode == 1)
        {
            // Espectrograma: frecuencia en vertical, el tiempo corre hacia la izquierda
            if (spectrogram.getWidth() != (int) plot.getWidth() || spectrogram.getHeight() != (int) plot.getHeight())
            {
                spectrogram = juce::Image (juce::Image::RGB, juce::jmax (8, (int) plot.getWidth()), juce::jmax (8, (int) plot.getHeight()), false);
                spectrogram.clear (spectrogram.getBounds(), kTape);
            }
            g.drawImage (spectrogram, plot);
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                const float yy = plot.getY() + plot.getHeight() * (1.0f - (float) (std::log (f / 20.0) / std::log (1000.0)));
                g.setColour (theme::paper.withAlpha (0.5f));
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f),
                            juce::Rectangle<float> (plot.getRight() + 4, yy - 7, 30, 14), juce::Justification::centredLeft);
            }
            g.drawText (T ("← tiempo"), juce::Rectangle<float> (plot.getX(), plot.getBottom() + 1, 120, 12), juce::Justification::centredLeft);
            return;
        }

        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (theme::paper.withAlpha (0.07f));
            g.drawVerticalLine ((int) x (f), plot.getY(), plot.getBottom());
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (x (f) - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        for (int db = 0; db >= -80; db -= 20)
        {
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 4, y ((float) db) - 7, 30, 14), juce::Justification::centredLeft);
        }

        if (mode == 2)
        {
            // Tercios de octava (ISO 266): 20 Hz a 20 kHz
            const int nb = 31;
            const float bw = plot.getWidth() / nb;
            for (int i = 0; i < nb; ++i)
            {
                const double fc = 20.0 * std::pow (2.0, i / 3.0), f1 = fc / std::pow (2.0, 1.0 / 6.0), f2 = fc * std::pow (2.0, 1.0 / 6.0);
                const double fs = proc.fs.load();
                double p = 0;
                for (int b = juce::jmax (1, (int) (f1 * fftSize / fs)); b <= juce::jmin (fftSize / 2, (int) (f2 * fftSize / fs)); ++b)
                    p += std::pow (10.0, spectrum[(size_t) b] / 10.0);
                const float v = (float) (10.0 * std::log10 (std::max (p, 1e-12)) + tiltDb() * std::log2 (fc / 1000.0) - 6.0);
                auto bar = juce::Rectangle<float> (plot.getX() + i * bw + 1.5f, y (juce::jlimit (bottom, top, v)), bw - 3.0f, 0.0f);
                bar = bar.withBottom (plot.getBottom());
                g.setColour (theme::bandColour (4).withAlpha (0.75f));
                g.fillRect (bar);
                if (specHold())
                {
                    double pp = 0;
                    for (int b = juce::jmax (1, (int) (f1 * fftSize / fs)); b <= juce::jmin (fftSize / 2, (int) (f2 * fftSize / fs)); ++b)
                        pp += std::pow (10.0, peakSpec[(size_t) b] / 10.0);
                    const float pv = (float) (10.0 * std::log10 (std::max (pp, 1e-12)) + tiltDb() * std::log2 (fc / 1000.0) - 6.0);
                    g.setColour (theme::paper);
                    g.fillRect (juce::Rectangle<float> (bar.getX(), y (juce::jlimit (bottom, top, pv)) - 1, bar.getWidth(), 2));
                }
            }
            return;
        }

        // Curva
        auto curve = [&] (std::function<float (double)> value)
        {
            juce::Path p;
            bool started = false;
            for (float px = plot.getX(); px <= plot.getRight(); px += 2.0f)
            {
                const double f = 20.0 * std::pow (1000.0, (px - plot.getX()) / plot.getWidth());
                const float yy = y (juce::jlimit (bottom, top, value (f)));
                if (! started) { p.startNewSubPath (px, yy); started = true; } else p.lineTo (px, yy);
            }
            return p;
        };
        const int ch = specChan();
        if (ch == 0)
        {
            auto p = curve ([&] (double f) { return tilted (spectrum, f); });
            juce::Path fill (p);
            fill.lineTo (plot.getRight(), plot.getBottom()); fill.lineTo (plot.getX(), plot.getBottom()); fill.closeSubPath();
            g.setColour (kFdr.withAlpha (0.22f));
            g.fillPath (fill);
            g.setColour (theme::paper.withAlpha (0.9f));
            g.strokePath (p, juce::PathStrokeType (1.4f));
        }
        else
        {
            const juce::Colour ca = ch == 1 ? theme::bandColour (5) : theme::paper, cb = ch == 1 ? theme::bandColour (0) : theme::bandColour (6);
            g.setColour (ca); g.strokePath (curve ([&] (double f) { return tilted (specA, f); }), juce::PathStrokeType (1.5f));
            g.setColour (cb); g.strokePath (curve ([&] (double f) { return tilted (specB, f); }), juce::PathStrokeType (1.5f));
            g.setFont (theme::font (9.5f, 700, 0.1f));
            auto lg = juce::Rectangle<float> (plot.getX() + 6, plot.getY() + 2, 160, 14);
            g.setColour (ca); g.drawText (ch == 1 ? T ("— IZQUIERDA") : T ("— CENTRO (M)"), lg, juce::Justification::centredLeft);
            g.setColour (cb); g.drawText (ch == 1 ? T ("— DERECHA") : T ("— LADOS (S)"), lg.translated (0, 14), juce::Justification::centredLeft);
        }
        if (specHold())
        {
            const float dashes[] { 4.0f, 3.0f };
            auto peak = curve ([&] (double f) { return tilted (peakSpec, f); });
            juce::Path dashed;
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, peak, dashes, 2);
            g.setColour (theme::bandColour (2).withAlpha (0.8f));
            g.fillPath (dashed);
            g.setColour (kOk.withAlpha (0.9f));
            g.strokePath (curve ([&] (double f) { return tiltedAvg (f); }), juce::PathStrokeType (1.6f));
            g.setFont (theme::font (9.5f, 700, 0.1f));
            auto lg = juce::Rectangle<float> (plot.getRight() - 160, plot.getY() + 2, 156, 14);
            g.setColour (theme::bandColour (2)); g.drawText (T ("- - PICO RETENIDO"), lg, juce::Justification::centredRight);
            g.setColour (kOk); g.drawText (T ("— MEDIA DEL TEMA"), lg.translated (0, 14), juce::Justification::centredRight);
        }
    }

    // --- Fase: cinco vistas --------------------------------------------------------
    void paintPhase (juce::Graphics& g)
    {
        card (g, phaseArea, T ("FASE E IMAGEN ESTÉREO"));
        auto& m = proc.meter;
        auto r = phaseArea.reduced (14, 12).withTrimmedTop (44);
        const int view = phaseView();
        auto bars = view >= 3 ? juce::Rectangle<int>() : r.removeFromBottom (64);

        auto corrBar = [&] (juce::Rectangle<int> b, const juce::String& label, double value)
        {
            g.setColour (theme::fg().withAlpha (0.75f));
            g.setFont (theme::font (9.5f, 700, 0.14f));
            g.drawText (label, b.removeFromTop (14), juce::Justification::centredLeft);
            g.drawText (num (value, 2), b.withY (b.getY() - 14).withHeight (14), juce::Justification::centredRight);
            auto bar = b.removeFromTop (10).toFloat();
            g.setColour (theme::fg().withAlpha (0.1f));
            g.fillRoundedRectangle (bar, 5.0f);
            const float mid = bar.getCentreX(), pos = mid + (float) juce::jlimit (-1.0, 1.0, value) * bar.getWidth() * 0.5f;
            g.setColour (value < 0 ? kFail : (value < 0.3 ? kWarn : kOk));
            g.fillRoundedRectangle (juce::Rectangle<float> (std::min (mid, pos), bar.getY(), std::abs (pos - mid) + 2, bar.getHeight()), 5.0f);
            g.setColour (theme::fg().withAlpha (0.5f));
            g.drawVerticalLine ((int) mid, bar.getY() - 2, bar.getBottom() + 2);
            g.setFont (theme::font (8.5f, 600));
            g.setColour (theme::fg().withAlpha (0.45f));
            g.drawText ("-1", bar.withY (bar.getBottom() + 1).withHeight (10).withWidth (20), juce::Justification::centredLeft);
            g.drawText ("+1", bar.withY (bar.getBottom() + 1).withHeight (10).withTrimmedLeft (bar.getWidth() - 20), juce::Justification::centredRight);
        };

        if (view == 3)
        {
            // Correlacion por bandas
            const char* names[] { "GRAVES (< 250 Hz)", "MEDIOS (250 Hz - 4 kHz)", "AGUDOS (> 4 kHz)" };
            const int h = juce::jmin (52, r.getHeight() / 4);
            corrBar (r.removeFromTop (h), T ("TODA LA SEÑAL"), m.correlation.load());
            for (int b = 0; b < 3; ++b) corrBar (r.removeFromTop (h), T (names[b]), m.bandCorr[(size_t) b].load());
            g.setColour (theme::fg().withAlpha (0.6f));
            g.setFont (theme::font (10.0f, 500));
            g.drawFittedText (T ("+1: en fase (mono). 0: sin relación (muy ancho). Negativo: fuera de fase, se pierde al sumar a mono."),
                              r.reduced (0, 4), juce::Justification::topLeft, 3);
            return;
        }
        if (view == 4)
        {
            // Historial de correlacion
            auto plot = r.withTrimmedBottom (14).toFloat();
            g.setColour (kTape);
            g.fillRoundedRectangle (plot, 6.0f);
            plot = plot.reduced (24, 16);
            auto yy = [&] (double v) { return plot.getCentreY() - (float) v * plot.getHeight() * 0.5f; };
            g.setColour (theme::paper.withAlpha (0.25f));
            g.drawHorizontalLine ((int) yy (0), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.08f));
            g.drawHorizontalLine ((int) yy (0.5), plot.getX(), plot.getRight());
            g.drawHorizontalLine ((int) yy (-0.5), plot.getX(), plot.getRight());
            g.setFont (theme::font (9.0f, 600));
            g.setColour (theme::paper.withAlpha (0.5f));
            g.drawText ("+1", juce::Rectangle<float> (plot.getX() - 22, yy (1) - 6, 20, 12), juce::Justification::centredRight);
            g.drawText ("0", juce::Rectangle<float> (plot.getX() - 22, yy (0) - 6, 20, 12), juce::Justification::centredRight);
            g.drawText ("-1", juce::Rectangle<float> (plot.getX() - 22, yy (-1) - 6, 20, 12), juce::Justification::centredRight);
            const int count = m.histCount.load(), w = m.histWrite.load(), N = hs::meter::LoudnessMeter::historySize;
            juce::Path p, neg;
            bool started = false;
            for (int i = 0; i < count; ++i)
            {
                const int idx = (w - count + i + N) % N;
                const float v = m.historyCorr[(size_t) idx].load();
                const float px = plot.getRight() - (float) (count - 1 - i) / (N - 1) * plot.getWidth();
                if (! started) { p.startNewSubPath (px, yy (v)); started = true; } else p.lineTo (px, yy (v));
                if (v < 0) neg.addRectangle (px, yy (0), plot.getWidth() / N + 1, yy (v) - yy (0));
            }
            g.setColour (kFail.withAlpha (0.45f));
            g.fillPath (neg);
            g.setColour (theme::bandColour (4));
            g.strokePath (p, juce::PathStrokeType (1.6f));
            g.setColour (theme::fg().withAlpha (0.6f));
            g.setFont (theme::font (9.5f, 600));
            g.drawText (T ("Últimos 2 minutos · en rojo, los momentos fuera de fase"), r.removeFromBottom (12), juce::Justification::centredLeft);
            return;
        }

        const int side = juce::jmin (r.getWidth(), r.getHeight());
        auto gon = r.withSizeKeepingCentre (side, side).toFloat();
        g.setColour (kTape);
        g.fillRoundedRectangle (gon, 6.0f);
        const int N = hs::meter::LoudnessMeter::scopeSize, w = m.scopeWrite.load();
        float peak = 1e-4f;
        for (int i = 0; i < N; ++i) peak = std::max (peak, std::max (std::abs (m.scopeL[(size_t) i]), std::abs (m.scopeR[(size_t) i])));
        // Zoom automatico: se aleja al momento si sube el nivel (nada sale de la caja) y se acerca
        // despacio cuando baja; con silencio no se amplifica mas de 30 dB.
        {
            const float target = juce::jlimit (1.0f, 31.6f, 1.0f / peak);
            gonScale = target < gonScale ? target : gonScale * 0.95f + 0.05f * target;
        }
        g.saveState();
        {
            juce::Path clip; clip.addRoundedRectangle (gon, 6.0f);
            g.reduceClipRegion (clip);
        }

        if (view == 2)
        {
            // Polar: semicirculo; cada muestra se coloca segun su angulo M/S.
            // Lo que esta fuera de fase se pliega dentro y se pinta en rojo.
            const auto base = juce::Point<float> (gon.getCentreX(), gon.getBottom() - 14);
            const float rad = juce::jmin (gon.getWidth() * 0.46f, gon.getHeight() - 28);
            g.setColour (theme::paper.withAlpha (0.12f));
            juce::Path arc;
            arc.addCentredArc (base.x, base.y, rad, rad, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (arc, juce::PathStrokeType (1.0f));
            for (float a : { -1.5708f, -0.7854f, 0.0f, 0.7854f, 1.5708f })
                g.drawLine (base.x, base.y, base.x + rad * std::sin (a), base.y - rad * std::cos (a));
            g.setFont (theme::font (9.0f, 700, 0.1f));
            g.setColour (theme::paper.withAlpha (0.5f));
            g.drawText ("M", juce::Rectangle<float> (base.x - 10, base.y - rad - 14, 20, 12), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (base.x - rad * 0.74f - 16, base.y - rad * 0.74f - 12, 14, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (base.x + rad * 0.74f + 2, base.y - rad * 0.74f - 12, 14, 12), juce::Justification::centred);
            g.drawText ("-S", juce::Rectangle<float> (base.x - rad - 6, base.y - 12, 20, 12), juce::Justification::centredLeft);
            g.drawText ("+S", juce::Rectangle<float> (base.x + rad - 14, base.y - 12, 20, 12), juce::Justification::centredRight);
            for (int i = 0; i < N; i += 2)
            {
                const int idx = (w + i) % N;
                const float L = m.scopeL[(size_t) idx] * gonScale, R = m.scopeR[(size_t) idx] * gonScale;
                float mid = (L + R) * 0.7071f, sd = (R - L) * 0.7071f;
                const bool out = mid < 0 && std::abs (mid) > std::abs (sd) * 0.05f;
                if (mid < 0) { mid = -mid; sd = -sd; }
                const float ang = std::atan2 (sd, mid), amp = juce::jmin (1.0f, std::sqrt (mid * mid + sd * sd));
                g.setColour ((out ? kFail : theme::bandColour (4)).withAlpha (0.55f));
                g.fillRect (base.x + amp * rad * std::sin (ang), base.y - amp * rad * std::cos (ang), 1.6f, 1.6f);
            }
        }
        else
        {
            const auto c = gon.getCentre();
            const float rad = side * 0.45f;
            g.setColour (theme::paper.withAlpha (0.12f));
            g.drawLine (c.x, gon.getY() + 6, c.x, gon.getBottom() - 6);
            g.drawLine (gon.getX() + 6, c.y, gon.getRight() - 6, c.y);
            g.drawLine (c.x - rad * 0.7f, c.y - rad * 0.7f, c.x + rad * 0.7f, c.y + rad * 0.7f);
            g.drawLine (c.x - rad * 0.7f, c.y + rad * 0.7f, c.x + rad * 0.7f, c.y - rad * 0.7f);
            g.setFont (theme::font (9.0f, 700, 0.1f));
            g.setColour (theme::paper.withAlpha (0.45f));
            g.drawText ("M", juce::Rectangle<float> (c.x - 10, gon.getY() + 4, 20, 12), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (c.x - rad * 0.75f - 14, c.y - rad * 0.75f - 12, 14, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (c.x + rad * 0.75f, c.y - rad * 0.75f - 12, 14, 12), juce::Justification::centred);

            if (view == 1)
            {
                // Lissajous con trazo (osciloscopio)
                juce::Path p;
                for (int i = 0; i < N; ++i)
                {
                    const int idx = (w + i) % N;
                    const float L = m.scopeL[(size_t) idx] * gonScale, R = m.scopeR[(size_t) idx] * gonScale;
                    const juce::Point<float> pt (c.x + (R - L) * 0.7071f * rad * 0.7f, c.y - (L + R) * 0.7071f * rad * 0.7f);
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                g.setColour (theme::bandColour (4).withAlpha (0.5f));
                g.strokePath (p, juce::PathStrokeType (0.8f));
            }
            else
            {
                g.setColour (theme::bandColour (4).withAlpha (0.55f));
                for (int i = 0; i < N; i += 2)
                {
                    const int idx = (w + i) % N;
                    const float L = m.scopeL[(size_t) idx] * gonScale, R = m.scopeR[(size_t) idx] * gonScale;
                    g.fillRect (c.x + (R - L) * 0.7071f * rad * 0.7f, c.y - (L + R) * 0.7071f * rad * 0.7f, 1.6f, 1.6f);
                }
            }
        }

        g.restoreState();

        corrBar (bars.removeFromTop (30), T ("CORRELACIÓN"), m.correlation.load());
        bars.removeFromTop (4);
        corrBar (bars.removeFromTop (30), T ("GRAVES (< 150 Hz)"), m.lowCorrelation.load());
    }

    // --- Veredicto del perfil ----------------------------------------------------
    void paintVerdict (juce::Graphics& g)
    {
        card (g, profileArea, T ("PERFIL DE ENTREGA"));
        const auto prof = proc.profile();
        const auto v = verdictFor (prof, proc.meter);
        auto r = profileArea.reduced (14, 12).withTrimmedTop (48);

        // Norma resumida
        g.setColour (theme::fg().withAlpha (0.75f));
        g.setFont (theme::font (10.5f, 600, 0.04f));
        juce::String spec;
        if (prof.gate == ld::Gate::LeqM) spec = T ("Máximo ") + num (prof.target) + " dB Leq(m)";
        else spec = T ("Objetivo ") + num (prof.target) + " LUFS" + (prof.tolLow < 50 ? T (" (±") + num (prof.tolHigh) + " LU)" : juce::String())
                    + T ("   ·   True peak ≤ ") + num (prof.maxTruePeak) + " dBTP";
        g.drawText (spec, r.removeFromTop (16), juce::Justification::centredLeft);
        r.removeFromTop (8);

        // Sello de estado
        auto badge = r.removeFromTop (34);
        const auto col = statusColour (v.overall);
        g.setColour (col);
        g.fillRoundedRectangle (badge.toFloat(), 17.0f);
        g.setColour (theme::white);
        g.setFont (theme::font (14.0f, 700, 0.2f));
        const juce::String word = proc.meter.measuredSeconds.load() < 3.0 ? T ("ESPERANDO SEÑAL")
                                : v.overall == ld::Status::Ok ? T ("ENCAJA") : v.overall == ld::Status::Warning ? T ("REVISAR") : T ("NO CUMPLE");
        g.drawText (word, badge, juce::Justification::centred);
        r.removeFromTop (10);

        for (auto& line : v.lines)
        {
            juce::AttributedString as;
            as.append (line, theme::font (11.0f, 500), theme::fg());
            juce::TextLayout tl;
            tl.createLayout (as, (float) r.getWidth());
            const int h = (int) std::ceil (tl.getHeight()) + 4;
            if (h > r.getHeight()) break;
            tl.draw (g, r.removeFromTop (h).toFloat());
        }
        if (prof.kind == ld::Kind::Normalization && std::abs (v.platformGain) > 0.05 && proc.meter.measuredSeconds.load() >= 3.0 && r.getHeight() > 18)
        {
            g.setColour (theme::fg());
            g.setFont (theme::font (11.0f, 700));
            g.drawText (T ("Ajuste de la plataforma: ") + (v.platformGain > 0 ? "+" : "") + num (v.platformGain) + " dB",
                        r.removeFromTop (18), juce::Justification::centredLeft);
        }
    }

    // --- Exportar ------------------------------------------------------------------
    void exportReport()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
        auto name = T ("Informe Caja Negra ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M") + ".pdf";
        chooser = std::make_unique<juce::FileChooser> (T ("Guardar informe (PDF, o .txt para texto)"), dir.getChildFile (name), "*.pdf;*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == juce::File()) return;
                if (f.hasFileExtension ("txt")) f.replaceWithText (proc.report(), false, false, "\n");
                else { auto pdfFile = f.withFileExtension ("pdf"); auto mb = proc.reportPdf (f.getFileNameWithoutExtension()); pdfFile.replaceWithData (mb.getData(), mb.getSize()); }
            });
    }

    void timerCallback() override
    {
        // Al terminar la reproduccion: transporte parado tras reproducir, 1,5 s de silencio
        // o la medida detenida (el anfitrion deja de llamar al proceso)
        {
            const double secs = proc.meter.measuredSeconds.load();
            const auto now = juce::Time::getMillisecondCounter();
            if (secs != lastMeasured) { lastMeasured = secs; lastMeasureMs = now; }
            if (proc.playStarts.load() != lastPlayStarts) { lastPlayStarts = proc.playStarts.load(); endDismissed = false; }
            const bool ended = secs >= 5.0 && (proc.stoppedAfterPlay.load() || proc.silentSeconds.load() > 1.5 || now - lastMeasureMs > 1500);
            if (! ended) endDismissed = false;
            const bool show = ended && ! endDismissed;
            if (show != endReport.isVisible())
            {
                endReport.setVisible (show);
                phaseViewBox.setVisible (! show);
                if (show) endReport.toFront (false);
            }
        }
        specChanBox.setEnabled (specMode() == 0);
        holdButton.setEnabled (specMode() != 1);
        updateSpectrum();
        repaint();
    }

    // Informe al terminar: tapa el perfil y la fase; un clic lo cierra hasta la proxima reproduccion
    struct Overlay : public juce::Component
    {
        std::function<void (juce::Graphics&)> painter;
        std::function<void()> onClick;
        void paint (juce::Graphics& g) override { if (painter) painter (g); }
        void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    } endReport;
    bool endDismissed = false;
    double lastMeasured = -1.0;
    juce::uint32 lastMeasureMs = 0;
    int lastPlayStarts = 0;

    void paintEndReport (juce::Graphics& g)
    {
        auto area = endReport.getLocalBounds();
        g.setColour (theme::bg());
        g.fillRect (area);
        area.removeFromTop (12);   // sitio para el titulo de la tarjeta
        const auto prof = proc.profile();
        auto& m = proc.meter;
        const auto checks = deliveryChecklist (prof, m);
        int nOk = 0, nFail = 0;
        for (auto& c : checks) { if (c.status == ld::Status::Ok) ++nOk; if (c.status == ld::Status::Fail) ++nFail; }

        card (g, area, T ("AL TERMINAR · ") + prof.name.toUpperCase());
        auto r = area.reduced (14, 12).withTrimmedTop (22);

        // Resumen
        {
            auto top = r.removeFromTop (30);
            const auto st = nFail > 0 ? ld::Status::Fail : (nOk == (int) checks.size() ? ld::Status::Ok : ld::Status::Warning);
            g.setColour (statusColour (st));
            auto badge = top.removeFromLeft (150);
            g.fillRoundedRectangle (badge.toFloat(), 15.0f);
            g.setColour (theme::white);
            g.setFont (theme::font (12.5f, 700, 0.16f));
            g.drawText (st == ld::Status::Ok ? T ("TODO CUMPLE") : st == ld::Status::Fail ? T ("NO CUMPLE") : T ("REVISAR"), badge, juce::Justification::centred);
            g.setColour (theme::fg().withAlpha (0.8f));
            g.setFont (theme::font (10.5f, 600, 0.04f));
            g.drawText ("  " + juce::String (nOk) + T (" de ") + juce::String ((int) checks.size()) + T (" superadas  ·  ") + timeString (m.measuredSeconds.load()),
                        top, juce::Justification::centredLeft);
        }
        r.removeFromTop (8);

        auto mark = [&] (juce::Rectangle<int> b, ld::Status st)
        {
            const auto c = b.toFloat().withSizeKeepingCentre (14.0f, 14.0f);
            g.setColour (statusColour (st));
            g.fillEllipse (c);
            g.setColour (theme::white);
            juce::Path p;
            if (st == ld::Status::Ok) { p.startNewSubPath (c.getX() + 3.5f, c.getCentreY()); p.lineTo (c.getX() + 6.0f, c.getBottom() - 4.0f); p.lineTo (c.getRight() - 3.5f, c.getY() + 4.0f); }
            else if (st == ld::Status::Fail) { p.startNewSubPath (c.getX() + 4, c.getY() + 4); p.lineTo (c.getRight() - 4, c.getBottom() - 4); p.startNewSubPath (c.getRight() - 4, c.getY() + 4); p.lineTo (c.getX() + 4, c.getBottom() - 4); }
            else { p.startNewSubPath (c.getCentreX(), c.getY() + 3.5f); p.lineTo (c.getCentreX(), c.getBottom() - 6.0f); p.startNewSubPath (c.getCentreX(), c.getBottom() - 3.8f); p.lineTo (c.getCentreX(), c.getBottom() - 3.6f); }
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        const int rowH = juce::jlimit (16, 21, (r.getHeight() - 150) / juce::jmax (1, (int) checks.size()));
        for (auto& c : checks)
        {
            auto row = r.removeFromTop (rowH);
            g.setColour (theme::fg().withAlpha (0.08f));
            g.drawHorizontalLine (row.getBottom() - 1, (float) row.getX(), (float) row.getRight());
            mark (row.removeFromLeft (20), c.status);
            row.removeFromLeft (4);
            g.setColour (c.status == ld::Status::Ok ? theme::fg() : statusColour (c.status).darker (0.2f));
            g.setFont (theme::font (10.5f, 700));
            g.drawText (c.value, row.removeFromRight (90), juce::Justification::centredRight);
            g.setColour (theme::fg());
            g.setFont (theme::font (10.5f, 500));
            g.drawText (c.label, row, juce::Justification::centredLeft);
        }

        r.removeFromTop (10);
        g.setColour (theme::fg());
        g.setFont (theme::font (10.0f, 700, 0.2f));
        g.drawText (T ("FASE Y COMPATIBILIDAD"), r.removeFromTop (16), juce::Justification::centredLeft);
        auto hint = r.removeFromBottom (14);
        for (auto& f : phaseReport (m))
        {
            juce::AttributedString as;
            as.append (f.text, theme::font (10.5f, 500), theme::fg());
            juce::TextLayout tl;
            tl.createLayout (as, (float) r.getWidth() - 24.0f);
            const int h = (int) std::ceil (tl.getHeight()) + 5;
            if (h > r.getHeight()) break;
            auto row = r.removeFromTop (h);
            mark (row.removeFromLeft (20).removeFromTop (16), f.status);
            row.removeFromLeft (4);
            tl.draw (g, row.toFloat());
        }
        g.setColour (theme::fg().withAlpha (0.55f));
        g.setFont (theme::font (9.0f, 600, 0.1f));
        g.drawText (T ("Clic para volver a la medida en directo  ·  se repite al terminar la próxima reproducción"), hint, juce::Justification::centredLeft);
    }

    TorreProcessor& proc;
    theme::LookAndFeel lnf;
    std::unique_ptr<hs::PresetBar> presetBar;
    juce::ComboBox profileBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> profileAtt;
    juce::TextButton resetButton { T ("REINICIAR") }, exportButton { T ("EXPORTAR INFORME") };
    juce::ToggleButton autoResetButton { T ("REINICIAR AL REPRODUCIR") };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoResetAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    static constexpr int fftOrder = 13, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> fftData, histL, histR, histM, histS, spectrum, specA, specB, peakSpec, scratch, scratchR;
    std::vector<double> avgPower;
    int avgFrames = 0, lastReset = -1;
    int histPos = 0;
    juce::Image spectrogram;
    juce::Rectangle<int> specPlot;
    juce::ComboBox specModeBox, specChanBox, specTiltBox, phaseViewBox;
    juce::ToggleButton holdButton { T ("PICO / MEDIA") };
    float gonScale = 1.0f;
    bool spectrogramDirty = false;
    juce::Image planeImage;

    juce::Rectangle<int> header, left, right, centre, historyArea, spectrumArea, readoutsArea, diagArea, profileArea, phaseArea;
};

juce::AudioProcessorEditor* TorreProcessor::createEditor() { return new TorreEditor (*this); }

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TorreProcessor(); }
#endif

// Para las pruebas y capturas: genera el informe PDF de una instancia
juce::MemoryBlock hsTorrePdf (juce::AudioProcessor& p) { return dynamic_cast<TorreProcessor&> (p).reportPdf (juce::String::fromUTF8 ("Máster de prueba")); }
