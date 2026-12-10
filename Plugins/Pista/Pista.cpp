// ============================================================================
//  Pista Libre GT, by Hankins Studio
//  Puerta para bateria (referencias: Black Salt Audio Silencer, Sonible
//  smart:gate, Oxford Drum Gate). Lo que la hace distinta de una puerta comun:
//   - Deteccion por tambor: cada modo filtra la senal de control para oir
//     solo su tambor (bombo, caja arriba, caja abajo, toms, charles o libre).
//   - Umbral automatico: escucha los golpes, separa los del tambor de los del
//     sangrado en dos grupos y pone el umbral entre los dos.
//   - Lookahead fijo de 5 ms: la puerta ya esta abierta cuando llega el ataque.
//   - Notas fantasma: golpes suaves con ataque limpio pasan aunque esten
//     por debajo del umbral.
//   - Quita-sangrado: mientras la puerta esta abierta, deja intacto el ataque
//     y despues baja la banda donde vive el sangrado (platos en bombo, caja y
//     toms; bombo y caja en el charles).
//   - Cierre natural: la ganancia cae en dB (exponencial), como el tambor.
// ============================================================================

#include "SmartParam.h"
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "LinkHub.h"

namespace theme = heq::theme;
namespace ui = hb::ui;
using ui::T;

namespace ids
{
    static const juce::String drum { "gt_drum" }, thresh { "gt_thresh" }, autoThr { "gt_auto" }, sens { "gt_sens" }, range { "gt_range" },
        attack { "gt_attack" }, length { "gt_length" }, release { "gt_release" }, ghost { "gt_ghost" }, debleed { "gt_debleed" }, listen { "gt_listen" }, link { "gt_link" };
}
static const juce::Colour kAccent = theme::bandColour (4), kClosed = theme::bandColour (0), kKey = theme::bandColour (2), kGhost = theme::bandColour (1);

// Filtro de deteccion, banda del sangrado y cuanto ataque se respeta, por tambor
struct DrumInfo { double keyHp, keyLp, bleedFc; bool bleedIsLow; double keepMs; };
static const DrumInfo kDrums[] = {
    {   30.0,   140.0, 3500.0, false,  8.0 },   // Bombo: platos y caja por arriba
    {  160.0,  2500.0, 7000.0, false, 12.0 },   // Caja arriba: charles por arriba
    { 1500.0,  8000.0,  150.0, true,  10.0 },   // Caja abajo: el bombo por abajo
    {   60.0,   500.0, 4000.0, false, 15.0 },   // Toms: platos por arriba
    { 6000.0, 18000.0,  500.0, true,   3.0 },   // Charles: bombo y caja por abajo
    {    0.0,     0.0, 6000.0, false, 10.0 },   // Libre: sin filtro
};
static juce::StringArray drumNames() { return { "Bombo", "Caja arriba", "Caja abajo", "Toms", "Charles", "Libre" }; }

static juce::AudioProcessorValueTreeState::ParameterLayout pistaLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto db = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return heq::theme::num (v, 1) + " dB"; });
    auto ms = AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return v < 10 ? heq::theme::num (v, 2) + " ms" : String (roundToInt (v)) + " ms"; });
    auto skewed = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi, 0.01f); r.setSkewForCentre (centre); return r; };
    StringArray names; for (auto& s : drumNames()) names.add (T (s.toRawUTF8()));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::drum, 1 }, T ("Tambor"), names, 1));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::thresh, 1 }, T ("Umbral"), NormalisableRange<float> (-60, 0, 0.1f), -30.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::autoThr, 1 }, T ("Umbral automático"), true));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::sens, 1 }, T ("Sensibilidad"), NormalisableRange<float> (0, 100, 0.1f), 50.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::range, 1 }, T ("Reducción"), NormalisableRange<float> (0, 80, 0.1f), 0.0f, db));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::attack, 1 }, T ("Apertura"), skewed (0.05f, 10.0f, 1.0f), 0.5f, ms));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::length, 1 }, T ("Duración"), skewed (10.0f, 1000.0f, 150.0f), 150.0f, ms));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::release, 1 }, T ("Cierre"), skewed (5.0f, 2000.0f, 200.0f), 200.0f, ms));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::ghost, 1 }, T ("Notas fantasma"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<::hs::SmartFloat> (ParameterID { ids::debleed, 1 }, T ("Quitar sangrado"), NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids::listen, 1 }, T ("Escuchar detector"), false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::link, 1 }, T ("Enlace"), StringArray { T ("Sin enlace"), "Grupo 1", "Grupo 2", "Grupo 3", "Grupo 4" }, 0));
    hs::addCommonParameters (l);
    return l;
}

using PV = std::vector<std::pair<juce::String, float>>;
static std::vector<hs::Preset> pistaPresets()
{
    using namespace ids;
    auto P = [] (const char* cat, const char* name, PV v) { return hs::Preset { T (cat), T (name), v }; };
    // Tambores: 0 Bombo, 1 Caja arriba, 2 Caja abajo, 3 Toms, 4 Charles, 5 Libre.
    // Referencias: puertas de bateria con apertura rapida (decenas de microsegundos a 1 ms), una
    // retencion de 20-40 ms contra el traqueteo y cierre segun la cola (Sound On Sound, Shure,
    // Produce Like A Pro); unos 10 dB de reduccion entre golpes para que suene natural.
    return {
        P ("Instrumento/Bombo", "Bombo limpio",                 { { drum, 0 }, { range, 40 }, { length, 120 }, { release, 160 }, { debleed, 30 } }),
        P ("Instrumento/Bombo", "Bombo con aire",               { { drum, 0 }, { range, 25 }, { length, 200 }, { release, 300 }, { debleed, 15 } }),
        P ("Instrumento/Bombo", "Para disparar samples",        { { drum, 0 }, { range, 80 }, { attack, 0.05f }, { length, 40 }, { release, 25 } }),
        P ("Instrumento/Bombo", "Doble pedal",                  { { drum, 0 }, { range, 60 }, { attack, 0.05f }, { length, 45 }, { release, 40 }, { sens, 40 } }),
        P ("Instrumento/Caja", "Arriba natural",                { { drum, 1 }, { range, 18 }, { length, 150 }, { release, 250 }, { ghost, 40 }, { debleed, 35 } }),
        P ("Instrumento/Caja", "Con notas fantasma",            { { drum, 1 }, { range, 15 }, { length, 130 }, { release, 220 }, { ghost, 85 }, { debleed, 25 } }),
        P ("Instrumento/Caja", "Controlada (10 dB)",            { { drum, 1 }, { range, 10 }, { length, 120 }, { release, 180 }, { ghost, 30 }, { debleed, 40 } }),
        P ("Instrumento/Caja", "Abajo: solo bordón",            { { drum, 2 }, { range, 30 }, { length, 110 }, { release, 140 }, { debleed, 50 } }),
        P ("Instrumento/Toms", "Abiertos",                      { { drum, 3 }, { range, 25 }, { length, 350 }, { release, 600 }, { debleed, 45 } }),
        P ("Instrumento/Toms", "Cortos y secos",                { { drum, 3 }, { range, 40 }, { length, 160 }, { release, 220 }, { debleed, 60 } }),
        P ("Instrumento/Toms", "Solo quitar ruido (10 dB)",     { { drum, 3 }, { range, 10 }, { length, 400 }, { release, 700 }, { debleed, 30 } }),
        P ("Instrumento/Charles", "Sin caja ni bombo",          { { drum, 4 }, { range, 12 }, { length, 70 }, { release, 90 }, { debleed, 55 } }),
        P ("Instrumento/Charles", "Abierto y cerrado",          { { drum, 4 }, { range, 8 }, { length, 150 }, { release, 250 }, { debleed, 40 } }),
        P ("Instrumento/Charles", "Solo sangrado",              { { drum, 4 }, { range, 0 }, { debleed, 65 } }),
        P ("Tarea/Limpiar", "Solo quitar sangrado",             { { drum, 1 }, { range, 0 }, { debleed, 70 } }),
        P ("Tarea/Limpiar", "Puerta suave para el directo",     { { drum, 5 }, { range, 12 }, { length, 250 }, { release, 400 }, { sens, 60 } }),
        P ("Tarea/Limpiar", "Puerta que no se nota",            { { drum, 1 }, { range, 8 }, { length, 300 }, { release, 900 }, { ghost, 100 } }),
        P ("Tarea/Efecto", "Cola cortada (gated)",              { { drum, 1 }, { range, 60 }, { attack, 0.1f }, { length, 180 }, { release, 20 } }),
        P ("Tarea/Efecto", "Puerta en el bajo",                 { { drum, 5 }, { range, 30 }, { length, 80 }, { release, 60 } }),
    };
}

// ============================================================================
class PistaProcessor : public hs::PluginBase
{
public:
    PistaProcessor() : PluginBase (pistaLayout(), "Pista", pistaPresets(), "Pista Libre GT") { linkSlot = hs::LinkHub::get().acquire(); }
    ~PistaProcessor() override { hs::LinkHub::get().release (linkSlot); }

    // Directo: sin lookahead (la puerta abre con el golpe, sin latencia)
    int currentLatency() const override { return output.structure (1) == 1 ? 0 : lookFull; }
    // el tambor cambia los filtros: con fundido, para que no salte
    void requestStructure() override { output.requestStructure ({ iv (ids::drum), bv (hs::cid::live) ? 1 : 0, bv (ids::listen) ? 1 : 0 }); }
    bool supportsLive() const override { return true; }

    void prepare (double sr, int, int) override
    {
        lookFull = juce::roundToInt (0.005 * sr); look = lookFull;
        fpLen = juce::jmax (8, juce::roundToInt (0.0025 * sr));
        fpLo.lowPass (150.0, sr); fpHi.highPass (3000.0, sr);
        resetState();
    }

    void resetState() override
    {
        for (auto& r : ring) r.fill (0);
        keyRing.fill (0);
        for (auto& f : keyF) f.reset();
        for (auto& c : bleedF) c.reset();
        wpos = 0; fastEnv = slowEnv = 0; bandValid = false; candPending = probeDone = false; fpLo.reset(); fpHi.reset(); bleedValid = false; bleedN = bleedW = 0; bleedLearned = 0; for (auto& e : onsetLog) e = {}; probe = 0; g = 1; hold = 0; tsh = 1 << 30; kS = 0; sinceOnset = 1 << 30; capture = 0; capPeak = 0;
        sinceGhost = 1 << 30; lastDrum = -1; histN = histW = 0; autoValid = false; autoThrDb = -30; outPk = inPk = keyPk = 0; gMin = 1; colFlags = 0; accN = 0;
        hits = 0; ghosts = 0;
    }

    void processInner (juce::AudioBuffer<float>& buffer, int nCh) override
    {
        const int n = buffer.getNumSamples();
        look = output.structure (1) == 1 ? 0 : lookFull;
        // Enlace entre instancias: hora en la linea de tiempo del DAW
        linkGroup = iv (ids::link);
        hs::LinkHub::get().setGroup (linkSlot, linkGroup);
        hasTimeline = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto t = pos->getTimeInSamples())
                {
                    hasTimeline = true;
                    if (*t != lastHostTime) { timeline = *t; lastHostTime = *t; }
                }
        const int drumIdx = juce::jlimit (0, 5, output.structure (0));
        if (drumIdx != lastDrum) setupDrum (drumIdx);
        const auto& d = kDrums[drumIdx];

        const double manualThr = v (ids::thresh), sens = v (ids::sens) / 100.0, ghost = v (ids::ghost) / 100.0, deb = v (ids::debleed) / 100.0;
        const double floorG = dyn::dbToGain (-v (ids::range));
        const double atkStep = (1.0 - floorG) / juce::jmax (1.0, v (ids::attack) * 0.001 * fs);
        const double relMul = dyn::dbToGain (-v (ids::range) / juce::jmax (1.0, v (ids::release) * 0.001 * fs));
        const int lenS = juce::roundToInt (v (ids::length) * 0.001 * fs);
        const bool listen = output.structure (2) == 1, useAuto = bv (ids::autoThr);
        const double fastRel = std::exp (-1.0 / (0.004 * fs)), slowK = 1.0 - std::exp (-1.0 / (0.04 * fs)), kK = 1.0 - std::exp (-1.0 / (0.008 * fs)), kFast = 1.0 - std::exp (-1.0 / (0.0006 * fs));
        const int refr = (int) (0.04 * fs), capLen = (int) (0.008 * fs), ghostRefr = (int) (0.06 * fs);
        const int keepS = look + (int) (d.keepMs * 0.001 * fs);
        const double thr = (useAuto && autoValid) ? autoThrDb : manualThr;
        const double ghostThr = thr - 18.0 * ghost;
        effThr = (float) thr;
        const int hop = juce::jmax (32, (int) (fs * 0.008));

        for (int i = 0; i < n; ++i)
        {
            // 1) deteccion (sin retraso): filtro del tambor, envolvente rapida y lenta
            double m = 0; for (int c = 0; c < nCh; ++c) m += buffer.getSample (c, i); m /= nCh;
            double key = m; for (auto& f : keyF) key = f.process (key);
            const double a = std::abs (key);
            fastEnv = a > fastEnv ? a : fastRel * fastEnv;
            slowEnv += slowK * (fastEnv - slowEnv);
            const double fDb = dyn::gainToDb (fastEnv + 1e-9), sDb = dyn::gainToDb (slowEnv + 1e-9);
            keyPk = std::max (keyPk, (float) fastEnv);

            // 2) estadistica de golpes para el umbral automatico (golpes y sangrado)
            if (++sinceOnset > refr && capture == 0 && fDb > -72.0 && fDb > sDb + 6.0)
            { capture = capLen; capPeak = fDb; sinceOnset = 0; probe = fpLen; probeE.fill (0); probeTime = timeline + i; probeWasHit = false; probeAge = 0; probeDone = false; }
            if (capture > 0) { capPeak = std::max (capPeak, fDb); if (--capture == 0) { addHit (capPeak, sens); logOnset(); } }

            // 3) la puerta
            ++sinceGhost;
            const double lo = fpLo.process (m), hi = fpHi.process (m);
            const std::array<double, 4> e { key * key, lo * lo, hi * hi, m * m };
            ++probeAge;
            if (probe > 0) { for (size_t b = 0; b < 4; ++b) probeE[b] += e[b]; if (--probe == 0) probeDone = true; }
            if (fDb > thr)
            {
                if (hold <= 0 || (tsh > refr && fDb > sDb + 6.0))   // golpe nuevo, no la cola del anterior
                {
                    tsh = 0; ++hits; colFlags |= 1; candPending = false; probeWasHit = true;
                    if (hasTimeline && linkGroup > 0) hs::LinkHub::get().publish (linkSlot, timeline + i);
                }
                hold = lenS;
            }
            else if (hold > 0 && fDb > thr - 3.0) hold = std::max (hold, lenS / 2);   // histeresis: el tambor aun suena
            // Fantasma: ataque limpio por debajo del umbral. Antes de abrir se mira su "huella" durante 2,5 ms
            // (como se reparte su energia entre graves, la banda del tambor y agudos) y se compara con la de
            // los golpes de verdad. El sangrado de otro tambor tiene otra huella.
            else if (ghost > 0.0 && hold <= 0 && ! candPending && bandValid && fDb > ghostThr && fDb - sDb > 10.0 && sinceGhost > ghostRefr && probeAge < (int) (0.006 * fs))
            { candPending = true; sinceGhost = 0; }
            // la huella se mide desde el inicio del golpe (2,5 ms): igual para golpes, sangrado y candidatos
            if (probeDone)
            {
                probeDone = false;
                if (probeWasHit || tsh <= probeAge) learnPrint (probeE);
                else if (candPending && hold <= 0 && ghostAccepted (probeE, ghost))
                { hold = (int) (0.6 * lenS); tsh = probeAge; ++ghosts; colFlags |= 2; }
                candPending = false;
            }
            if (hold > 0) { --hold; g = std::min (1.0, g + atkStep); }
            else g = std::max (floorG, g * relMul);
            ++tsh;
            {   // el ataque queda intacto: baja a 0 enseguida (antes de que llegue, gracias al lookahead) y sube despacio
                const double tgt = tsh < keepS ? 0.0 : deb;
                kS += (tgt - kS) * (tgt < kS ? kFast : kK);
            }

            // 4) audio retrasado "look" muestras: la puerta se abre antes del ataque
            const int rd = (wpos - look + kRing) & (kRing - 1);
            keyRing[(size_t) wpos] = (float) key;
            float pin = 0, pout = 0;
            for (int c = 0; c < nCh; ++c)
            {
                ring[(size_t) c][(size_t) wpos] = buffer.getSample (c, i);
                const double x = ring[(size_t) c][(size_t) rd];
                const double lp = bleedF[(size_t) c].process (x);
                double y = d.bleedIsLow ? x - kS * lp : x - kS * (x - lp);
                y = listen ? (double) keyRing[(size_t) rd] : y * g;
                pin = std::max (pin, (float) std::abs (x)); pout = std::max (pout, (float) std::abs (y));
                buffer.setSample (c, i, (float) y);
            }
            wpos = (wpos + 1) & (kRing - 1);

            // 5) columnas para la pantalla
            inPk = std::max (inPk, pin); outPk = std::max (outPk, pout); gMin = std::min (gMin, (float) g);
            if (++accN >= hop)
            {
                scope.push ({ inPk, outPk, keyPk, gMin, colFlags });
                accN = 0; inPk = outPk = keyPk = 0; gMin = 1; colFlags = 0;
            }
        }
        open = hold > 0;
        gateNow = (float) g;
        timeline += n;
        if (hasTimeline && linkGroup > 0) learnFromLink();
        linkedTracks = linkGroup > 0 ? hs::LinkHub::get().countInGroup (linkGroup) : 0;
    }

    struct Col { float in = 0, out = 0, key = 0, gate = 1; int flags = 0; };
    hs::ScopeRing<Col, 360> scope;
    std::atomic<float> effThr { -30 }, gateNow { 1 };
    std::atomic<bool> open { false }, autoReady { false };
    std::atomic<int> hits { 0 }, ghosts { 0 }, linkedTracks { 0 }, bleedLearned { 0 };
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Pista Libre GT"; }
    double getTailLengthSeconds() const override { return 2.0; }

    // Para las pruebas: el umbral que ha aprendido
    double learnedThreshold() const { return autoValid ? autoThrDb : -999.0; }
    double bandFp() const { return bandValid ? hitPrint[2] : -999.0; }

private:
    static constexpr int kRing = 4096, kHist = 48;

    void setupDrum (int idx)
    {
        const auto& d = kDrums[idx];
        const double ny = 0.45 * fs;
        if (d.keyHp > 0) { keyF[0].highPass (d.keyHp, fs); keyF[1].highPass (d.keyHp, fs); } else { keyF[0].identity(); keyF[1].identity(); }
        if (d.keyLp > 0 && d.keyLp < ny) { keyF[2].lowPass (d.keyLp, fs); keyF[3].lowPass (d.keyLp, fs); } else { keyF[2].identity(); keyF[3].identity(); }
        for (auto& f : keyF) f.reset();
        for (auto& c : bleedF) { c.lowPass (juce::jmin (d.bleedFc, ny), fs); c.reset(); }
        lastDrum = idx; histN = histW = 0; bandValid = false; candPending = probeDone = false; bleedValid = false; bleedN = bleedW = 0; fpLo.reset(); fpHi.reset(); autoValid = false; autoReady = false; kS = 0;
    }

    // Huella de los golpes de verdad: parte de la energia de los primeros 2,5 ms que cae en la banda del tambor
    static std::array<double, 3> profile (const std::array<double, 4>& E)
    { std::array<double, 3> r {}; for (size_t b = 0; b < 3; ++b) r[b] = 10.0 * std::log10 ((E[b] + 1e-20) / (E[3] + 1e-20)); return r; }
    void learnPrint (const std::array<double, 4>& E)
    {
        const auto r = profile (E);
        for (size_t b = 0; b < 3; ++b) hitPrint[b] = bandValid ? hitPrint[b] + 0.25 * (r[b] - hitPrint[b]) : r[b];
        bandValid = true;
    }
    double printDistance (const std::array<double, 4>& E) const
    { const auto r = profile (E); double d = 0; for (size_t b = 0; b < 3; ++b) d = std::max (d, std::abs (r[b] - hitPrint[b])); return d; }

    // Notas fantasma: se parecen a los golpes de verdad... y, si hay otras pistas
    // enlazadas, no se parecen al sangrado que se ha aprendido de ellas.
    bool ghostAccepted (const std::array<double, 4>& E, double ghost) const
    {
        const double dHit = printDistance (E);
        if (dHit >= 2.5 + 3.0 * ghost) return false;   // mas fantasma, mas tolerante
        if (! bleedValid) return true;
        const auto r = profile (E); double dBleed = 1e9;   // el sangrado mas parecido de los aprendidos
        for (int k = 0; k < bleedN; ++k)
        {
            double d = 0; for (size_t b = 0; b < 3; ++b) d = std::max (d, std::abs (r[b] - bleedPrints[(size_t) k][b]));
            dBleed = std::min (dBleed, d);
        }
        return dHit + 1.0 < dBleed;
    }

    // Cada golpe detectado (de verdad o no) se apunta con su hora y su huella
    void logOnset()
    {
        if (probe > 0) return;   // la huella aun no esta completa (golpes muy seguidos): se descarta
        auto& e = onsetLog[(size_t) logW]; logW = (logW + 1) % kLog;
        e.t = probeTime; e.E = probeE; e.hit = probeWasHit || tsh <= 2 * (int) (0.008 * fs); e.pending = hasTimeline && linkGroup > 0;
    }

    // Con 30 ms de margen (las otras pistas ya han pasado por ese instante): si en
    // ese momento otra pista enlazada tuvo un golpe y aqui no hubo golpe de verdad,
    // lo que se oyo aqui era su sangrado. Se aprende su huella.
    void learnFromLink()
    {
        const int64_t margin = (int64_t) (0.03 * fs), tol = (int64_t) (0.004 * fs);
        for (auto& e : onsetLog)
        {
            if (! e.pending || e.t > timeline - margin) continue;
            e.pending = false;
            if (e.hit || ! hs::LinkHub::get().otherHitNear (linkSlot, linkGroup, e.t, tol)) continue;
            bleedPrints[(size_t) bleedW] = profile (e.E); bleedW = (bleedW + 1) % kBleed; bleedN = std::min (bleedN + 1, kBleed);
            bleedValid = true; ++bleedLearned;
        }
    }

    // Umbral automatico: separa los picos en dos grupos (metodo de Otsu) y
    // se coloca entre el grupo del sangrado y el de los golpes de verdad.
    void addHit (double peakDb, double sens)
    {
        hist[(size_t) histW] = peakDb; histW = (histW + 1) % kHist; histN = std::min (histN + 1, kHist);
        if (histN < 6) return;
        std::array<double, kHist> s {}; for (int i = 0; i < histN; ++i) s[(size_t) i] = hist[(size_t) i];
        std::sort (s.begin(), s.begin() + histN);
        double total = 0; for (int i = 0; i < histN; ++i) total += s[(size_t) i];
        double best = -1, sum0 = 0; int split = 0;
        for (int i = 1; i < histN; ++i)
        {
            sum0 += s[(size_t) i - 1];
            const double w0 = i, w1 = histN - i, m0 = sum0 / w0, m1 = (total - sum0) / w1;
            const double between = w0 * w1 * (m1 - m0) * (m1 - m0);
            if (between > best) { best = between; split = i; }
        }
        const double lo = s[(size_t) split - 1], hi = s[(size_t) split];
        const double m0 = [&] { double a = 0; for (int i = 0; i < split; ++i) a += s[(size_t) i]; return a / split; }();
        const double m1 = (total - m0 * split) / (histN - split);
        double t;
        if (m1 - m0 > 6.0) t = hi - (hi - lo) * (0.15 + 0.7 * sens);                  // dos grupos: entre los dos
        else t = s[0] - 3.0 - 6.0 * sens;                                            // un solo grupo: todos son golpes
        autoThrDb = juce::jlimit (-70.0, 0.0, t); autoValid = true; autoReady = true;
    }

    std::array<std::array<float, kRing>, 2> ring {};
    std::array<float, kRing> keyRing {};
    std::array<dyn::Biquad, 4> keyF;
    std::array<dyn::Biquad, 2> bleedF;
    std::array<double, kHist> hist {};
    int look = 240, lookFull = 240, wpos = 0, hold = 0, tsh = 0, sinceOnset = 0, capture = 0, sinceGhost = 0, lastDrum = -1, histN = 0, histW = 0, accN = 0, colFlags = 0;
    double fastEnv = 0, slowEnv = 0, g = 1, kS = 0, capPeak = 0, autoThrDb = -30;
    bool autoValid = false, bandValid = false;
    int fpLen = 120, probeAge = 1 << 30;
    bool candPending = false, probeDone = false;
    std::array<double, 3> hitPrint {};
    static constexpr int kBleed = 12;
    std::array<std::array<double, 3>, kBleed> bleedPrints {};
    int bleedN = 0, bleedW = 0;
    bool bleedValid = false;
    // enlace
    struct LoggedOnset { int64_t t = 0; std::array<double, 4> E {}; bool hit = false, pending = false; };
    static constexpr int kLog = 32;
    std::array<LoggedOnset, kLog> onsetLog {};
    int logW = 0, probe = 0, linkSlot = -1, linkGroup = 0;
    std::array<double, 4> probeE {};
    int64_t probeTime = 0, timeline = 0, lastHostTime = INT64_MIN;
    bool probeWasHit = false, hasTimeline = false;
    dyn::Biquad fpLo, fpHi;
    float inPk = 0, outPk = 0, keyPk = 0, gMin = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PistaProcessor)
};

// ============================================================================
// Pantalla: forma de onda que corre, nivel del detector, umbral (se arrastra)
// y en rojo suave lo que la puerta cierra.
class PistaDisplay : public juce::Component, private juce::Timer
{
public:
    PistaDisplay (PistaProcessor& p) : proc (p) { setOpaque (true); plane = theme::plane(); startTimerHz (30); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    ~PistaDisplay() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        hs::paintDarkBackground (g, r, plane);
        auto a = r.reduced (12, 10);
        auto title = a.removeFromTop (16);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.18f));
        g.drawText (T ("FORMA DE ONDA · DETECTOR · UMBRAL"), title, juce::Justification::centredLeft);
        {
            auto lg = title; g.setFont (theme::font (9.5f, 700, 0.1f));
            g.setColour (kClosed); g.drawText (T ("■ CERRADA"), lg.removeFromRight (84), juce::Justification::centredRight);
            g.setColour (kAccent); g.drawText (T ("■ PASA"), lg.removeFromRight (64), juce::Justification::centredRight);
            g.setColour (kKey); g.drawText (T ("— DETECTOR"), lg.removeFromRight (96), juce::Justification::centredRight);
        }
        a.removeFromTop (6);
        auto right = a.removeFromRight (190); a.removeFromRight (12);
        plot = a.withTrimmedRight (34);
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 4;
        auto off = [&] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * hh; };
        auto yv = [&] (float lin) { return off ((float) dyn::gainToDb (lin + 1e-9)); };
        for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
        {
            const float o = off (db);
            g.setColour (theme::paper.withAlpha (0.07f)); g.drawHorizontalLine ((int) (mid - o), plot.getX(), plot.getRight()); g.drawHorizontalLine ((int) (mid + o), plot.getX(), plot.getRight());
            g.setColour (theme::paper.withAlpha (0.45f)); g.setFont (theme::font (9.5f, 600));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getRight() + 4, mid - o - 6, 30, 12), juce::Justification::centredLeft);
        }
        const int N = 360; const float dx = plot.getWidth() / (float) N;
        // zona cerrada: franja roja suave, continua
        for (int i = 0; i < N; ++i)
        {
            const float closed = 1.0f - proc.scope.ago (N - 1 - i).gate;
            if (closed > 0.02f && proc.v (ids::range) > 0.05f)
            {
                const int x0 = juce::roundToInt (plot.getX() + i * dx), x1 = juce::roundToInt (plot.getX() + (i + 1) * dx);
                g.setColour (kClosed.withAlpha (0.2f * juce::jmin (1.0f, closed * 1.3f)));
                g.fillRect (x0, (int) plot.getY(), juce::jmax (1, x1 - x0), (int) plot.getHeight());
            }
        }
        auto env = [&] (int which)
        {
            juce::Path p;
            auto val = [&] (int i) { const auto& c = proc.scope.ago (N - 1 - i); return which == 0 ? c.in : c.out; };
            for (int i = 0; i < N; ++i) { const float px = plot.getX() + (i + 0.5f) * dx, h = yv (val (i)); if (i == 0) p.startNewSubPath (px, mid - h); else p.lineTo (px, mid - h); }
            for (int i = N - 1; i >= 0; --i) p.lineTo (plot.getX() + (i + 0.5f) * dx, mid + yv (val (i)));
            p.closeSubPath(); return p;
        };
        g.setColour (kAccent.withAlpha (0.5f)); g.fillPath (env (1));
        g.setColour (theme::paper.withAlpha (0.75f)); g.strokePath (env (0), juce::PathStrokeType (1.0f));
        // nivel del detector (lo que compara con el umbral)
        juce::Path kp;
        for (int i = 0; i < N; ++i) { const float px = plot.getX() + (i + 0.5f) * dx, py = mid - yv (proc.scope.ago (N - 1 - i).key); if (i == 0) kp.startNewSubPath (px, py); else kp.lineTo (px, py); }
        g.setColour (kKey); g.strokePath (kp, juce::PathStrokeType (1.4f));
        // marcas de golpe (arriba): solidas los golpes, amarillas las notas fantasma
        for (int i = 0; i < N; ++i)
        {
            const int f = proc.scope.ago (N - 1 - i).flags; if (f == 0) continue;
            const float px = plot.getX() + (i + 0.5f) * dx;
            g.setColour ((f & 1) ? theme::paper.withAlpha (0.9f) : kGhost);
            juce::Path tri; tri.addTriangle (px - 4, plot.getY(), px + 4, plot.getY(), px, plot.getY() + 7); g.fillPath (tri);
        }
        // umbral: linea a la altura del nivel; discontinua si es automatico
        const float thr = proc.effThr.load(), ty = mid - off (thr);
        const bool isAuto = proc.bv (ids::autoThr);
        g.setColour (theme::paper);
        if (isAuto) { const float dash[] { 8.0f, 5.0f }; g.drawDashedLine ({ plot.getX(), ty, plot.getRight(), ty }, dash, 2, 1.4f); }
        else g.drawHorizontalLine ((int) ty, plot.getX(), plot.getRight());
        g.setFont (theme::font (9.5f, 700, 0.08f));
        g.drawText ((isAuto ? T ("UMBRAL AUTO ") : T ("UMBRAL ")) + heq::theme::num (thr, 1) + " dB",
                    juce::Rectangle<float> (plot.getX() + 6, ty - 15, 220, 13), juce::Justification::centredLeft);
        if (proc.v (ids::ghost) > 0.5f)
        {
            const float gy = mid - off (thr - 18.0f * proc.v (ids::ghost) / 100.0f);
            g.setColour (kGhost.withAlpha (0.6f)); const float dash[] { 3.0f, 4.0f }; g.drawDashedLine ({ plot.getX(), gy, plot.getRight(), gy }, dash, 2, 1.0f);
        }

        // Estado: luz de la puerta y contadores
        auto box = right.reduced (6, 4);
        g.setColour (theme::paper.withAlpha (0.8f)); g.setFont (theme::font (10.0f, 700, 0.16f));
        g.drawText (T ("PUERTA"), box.removeFromTop (18), juce::Justification::centred);
        const float gn = proc.gateNow.load();
        {
            // BARRERA: se levanta con la puerta (sigue la apertura y el cierre reales)
            using juce::Colour;
            auto scene = box.removeFromTop (juce::jmin (210.0f, box.getHeight() * 0.6f));
            const float groundY = scene.getBottom() - 6;
            g.setColour (Colour (0xff17222c)); g.fillRect (scene.withTop (groundY));
            g.setColour (Colour (0xfff2b544).withAlpha (0.6f));
            for (float xx = scene.getX() + 4; xx < scene.getRight(); xx += 18) g.fillRect (xx, groundY + 2, 9.0f, 2.0f);
            const float postW = 14, postH = scene.getHeight() * 0.3f;
            auto post = juce::Rectangle<float> (scene.getX() + 40, groundY - postH, postW, postH);
            g.setColour (Colour (0xff8c98a3)); g.fillRoundedRectangle (post, 2.0f);
            g.setColour (Colour (0xff4f5b66)); g.drawRoundedRectangle (post, 2.0f, 1.0f);
            const juce::Point<float> pivot (post.getCentreX(), post.getY() + 8);
            // luz de la barrera: verde abierta, roja cerrada (ambar si hay notas fantasma activas)
            const auto lightC = gn > 0.5f ? Colour (0xff5fe08a) : Colour (0xffe03b3b);
            g.setColour (lightC.withAlpha (0.3f)); g.fillEllipse (post.getX() - 26, post.getY() + 14, 22, 22);
            g.setColour (lightC); g.fillEllipse (post.getX() - 20, post.getY() + 20, 10, 10);
            // brazo con franjas rojas y blancas
            // que el brazo levantado no se salga del panel
            const float len = juce::jmin (scene.getRight() - pivot.x - 8, pivot.y - scene.getY() - 4);
            const float ang = -juce::MathConstants<float>::halfPi * 0.92f * juce::jlimit (0.0f, 1.0f, gn);
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (right.toNearestInt());
            g.addTransform (juce::AffineTransform::rotation (ang, pivot.x, pivot.y));
            auto arm = juce::Rectangle<float> (pivot.x, pivot.y - 4, len, 8);
            g.setColour (Colour (0xfff4f1ea)); g.fillRoundedRectangle (arm, 3.0f);
            g.setColour (Colour (0xffe03b3b));
            for (float xx = arm.getX() + 16; xx < arm.getRight() - 8; xx += 28) g.fillRect (xx, arm.getY(), 14.0f, arm.getHeight());
            g.setColour (Colour (0xff4f5b66)); g.drawRoundedRectangle (arm, 3.0f, 1.0f);
            g.setColour (Colour (0xff2c353f)); g.fillEllipse (pivot.x - 5, pivot.y - 5, 10, 10);
        }
        g.setColour (theme::paper.withAlpha (0.85f)); g.setFont (theme::font (11.0f, 700));
        g.drawText (gn > 0.5f ? T ("ABIERTA") : T ("CERRADA"), box.removeFromTop (20), juce::Justification::centred);
        box.removeFromTop (10);
        g.setFont (theme::font (9.5f, 600, 0.06f)); g.setColour (theme::paper.withAlpha (0.65f));
        g.drawText (T ("GOLPES ") + juce::String (proc.hits.load()), box.removeFromTop (16), juce::Justification::centred);
        g.setColour (kGhost.withAlpha (0.9f));
        g.drawText (T ("FANTASMA ") + juce::String (proc.ghosts.load()), box.removeFromTop (16), juce::Justification::centred);
        if (isAuto)
        {
            g.setColour (theme::paper.withAlpha (0.55f));
            g.drawText (proc.autoReady.load() ? T ("UMBRAL APRENDIDO") : T ("ESCUCHANDO…"), box.removeFromTop (16), juce::Justification::centred);
        }
        if (const int grp = proc.iv (ids::link); grp > 0)
        {
            box.removeFromTop (6);
            g.setColour (kKey.withAlpha (0.9f));
            g.drawText (T ("GRUPO ") + juce::String (grp) + " · " + juce::String (proc.linkedTracks.load()) + T (" PISTAS"), box.removeFromTop (16), juce::Justification::centred);
            g.setColour (theme::paper.withAlpha (0.55f));
            g.drawText (T ("SANGRADOS: ") + juce::String (proc.bleedLearned.load()), box.removeFromTop (16), juce::Justification::centred);
        }
    }

    // Arrastrar en la pantalla mueve el umbral (y pasa a manual)
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! plot.contains (e.position)) return;
        dragging = true;
        if (auto* a = proc.apvts.getParameter (ids::autoThr)) { a->beginChangeGesture(); a->setValueNotifyingHost (0.0f); a->endChangeGesture(); }
        if (auto* t = proc.apvts.getParameter (ids::thresh)) t->beginChangeGesture();
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float mid = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 4;
        const float db = juce::jlimit (-60.0f, 0.0f, std::abs (mid - e.position.y) / hh * 60.0f - 60.0f);
        if (auto* t = proc.apvts.getParameter (ids::thresh)) t->setValueNotifyingHost (t->convertTo0to1 (db));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) if (auto* t = proc.apvts.getParameter (ids::thresh)) t->endChangeGesture();
        dragging = false;
    }

private:
    void timerCallback() override { repaint(); }
    PistaProcessor& proc;
    juce::Image plane;
    juce::Rectangle<float> plot;
    bool dragging = false;
};

class PistaPanel : public vintage::ModePanel, private juce::Timer
{
public:
    explicit PistaPanel (juce::AudioProcessorValueTreeState& s) : ModePanel (s)
    {
        drm = combo (ids::drum, T ("TAMBOR"), T ("Qué tambor escucha el detector. Cada modo filtra la señal para no confundirse con el sangrado"));
        { juce::StringArray names; for (auto& n : drumNames()) names.add (T (n.toRawUTF8())); drm->box->setItems (names); }
        thr = knob (ids::thresh, T ("UMBRAL"), theme::bandColour (3), T ("Nivel del detector que abre la puerta. También puedes arrastrarlo en la pantalla"));
        sns = knob (ids::sens, T ("SENSIBILIDAD"), theme::bandColour (3), T ("Con umbral automático: más alto deja pasar golpes más suaves; más bajo es más estricto con el sangrado"));
        aut = toggle (ids::autoThr, T ("UMBRAL AUTOMÁTICO"), kKey, T ("Escucha los golpes, separa los del tambor de los del sangrado y pone el umbral entre los dos"));
        lis = toggle (ids::listen, T ("ESCUCHAR DETECTOR"), kKey, T ("Oyes lo que oye el detector: sirve para elegir el modo de tambor"));
        rng = knob (ids::range, T ("REDUCCIÓN"), kAccent, T ("Cuánto baja la puerta al cerrarse. 0 dB: no hace nada (en blanco)"));
        atk = knob (ids::attack, T ("APERTURA"), kAccent, T ("Lo que tarda en abrirse. Con el lookahead de 5 ms, el ataque del golpe llega con la puerta ya abierta"));
        len = knob (ids::length, T ("DURACIÓN"), kAccent, T ("Cuánto se queda abierta después del golpe"));
        rel = knob (ids::release, T ("CIERRE"), kAccent, T ("Lo que tarda en cerrarse. Cae en dB, como el propio tambor: suena natural"));
        gho = knob (ids::ghost, T ("FANTASMAS"), kGhost, T ("Deja pasar golpes suaves por debajo del umbral si tienen un ataque limpio"));
        deb = knob (ids::debleed, T ("SANGRADO"), kClosed, T ("Respeta el ataque y luego baja la banda del sangrado mientras la puerta está abierta"));
        lnk = combo (ids::link, T ("ENLACE"), T ("Pon el mismo grupo en las puertas de bombo, caja, toms... Cada una aprende cómo suena el sangrado de las demás y deja de confundirlo con notas fantasma"));
        lnk->box->setItems ({ T ("Sin enlace"), "Grupo 1", "Grupo 2", "Grupo 3", "Grupo 4" });
        startTimerHz (10);
    }
    ~PistaPanel() override { stopTimer(); }
    // Con umbral automatico manda la sensibilidad; en manual, el umbral: el otro mando se atenua
    void timerCallback() override
    {
        const bool a = apvts.getRawParameterValue (ids::autoThr)->load() > 0.5f;
        thr->slider.setAlpha (a ? 0.4f : 1.0f); thr->label.setAlpha (a ? 0.5f : 1.0f);
        sns->slider.setAlpha (a ? 1.0f : 0.4f); sns->label.setAlpha (a ? 1.0f : 0.5f);
    }
    void paint (juce::Graphics& g) override
    {
        ui::paintGroup (g, g1, T ("DETECCIÓN"), theme::bandColour (3));
        ui::paintGroup (g, g2, T ("PUERTA"), kAccent);
        ui::paintGroup (g, g3, T ("LIMPIEZA"), kClosed);
    }
    void resized() override
    {
        auto p = getLocalBounds().withTrimmedTop (10);
        const float t = (float) p.getWidth() - 24;
        g1 = p.removeFromLeft (juce::roundToInt (t * 0.38f)); p.removeFromLeft (12);
        g2 = p.removeFromLeft (juce::roundToInt (t * 0.38f)); p.removeFromLeft (12); g3 = p;
        {
            auto r = g1.reduced (10, 14).withTrimmedTop (4);
            auto top = r.removeFromTop (48); place (top.removeFromLeft (top.getWidth() / 2 - 4), drm);
            top.removeFromLeft (8); aut->button.setBounds (top.removeFromTop (22)); top.removeFromTop (4); lis->button.setBounds (top.removeFromTop (22));
            r.removeFromTop (4); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), thr); place (r, sns);
        }
        { auto r = g2.reduced (10, 14).withTrimmedTop (8); const int w = r.getWidth() / 4; place (r.removeFromLeft (w), rng); place (r.removeFromLeft (w), atk); place (r.removeFromLeft (w), len); place (r, rel); }
        { auto r = g3.reduced (10, 14).withTrimmedTop (4); place (r.removeFromTop (48), lnk); r.removeFromTop (2); const int w = r.getWidth() / 2; place (r.removeFromLeft (w), gho); place (r, deb); }
    }
private:
    Knob* thr {}, * sns {}, * rng {}, * atk {}, * len {}, * rel {}, * gho {}, * deb {}; Combo* drm {}, * lnk {}; Toggle* aut {}, * lis {};
    juce::Rectangle<int> g1, g2, g3;
};

juce::AudioProcessorEditor* PistaProcessor::createEditor()
{
    return new hs::ShellEditor (*this, "PISTA LIBRE GT",
        [this] { return output.structure (1) == 1 ? T ("DIRECTO · SIN LATENCIA") : T ("LOOKAHEAD 5 ms"); },
        std::make_unique<PistaDisplay> (*this), std::make_unique<PistaPanel> (apvts), 1000, 680, 250);
}

#ifndef HB_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PistaProcessor(); }
#endif
