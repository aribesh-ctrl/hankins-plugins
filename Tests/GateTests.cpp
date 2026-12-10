// Pruebas numericas de Pista Libre GT (puerta de bateria)
#include <juce_gui_basics/juce_gui_basics.h>
#define HB_NO_PLUGIN_ENTRY 1
#include "PluginShell.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "DrumSignal.h"
#include "LinkHub.h"
#include "SpectrumPair.h"   // cabeceras comunes fuera de los espacios de nombres de cada plugin
#include "ScopeWindow.h"
#include <cstdio>

namespace gt {
#include "../Plugins/Pista/Pista.cpp"
}
namespace cb {
#include "../Plugins/Cabina/Cabina.cpp"
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new gt::PistaProcessor(); }

static int fails = 0;
static void check (const char* n, bool ok, double v) { std::printf ("%s %-78s %10.4g\n", ok ? "OK  " : "FALLO", n, v); if (! ok) ++fails; }
static constexpr double fs = 48000.0;
static void setP (hs::PluginBase& p, const juce::String& id, float v) { auto* x = p.apvts.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); }
static std::unique_ptr<gt::PistaProcessor> make() { auto p = std::make_unique<gt::PistaProcessor>(); p->setPlayConfigDetails (2, 2, fs, 480); p->prepareToPlay (fs, 480); return p; }
static void runAll (hs::PluginBase& p, std::vector<float>& l, std::vector<float>& r)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < (int) l.size(); pos += 480)
    {
        const int k = std::min (480, (int) l.size() - pos);
        float* chs[2] { l.data() + pos, r.data() + pos };
        juce::AudioBuffer<float> b (chs, 2, k); p.processBlock (b, m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (0);
    }
}
static std::vector<float> drums (int n, int mic) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = (float) drumsig::sample (i, fs, mic); return v; }
static double rmsDb (const std::vector<float>& x, int a, int b) { double e = 0; for (int i = a; i < b; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return 10 * std::log10 (e / (b - a) + 1e-30); }
static double peakDb (const std::vector<float>& x, int a, int b) { double m = 0; for (int i = a; i < b; ++i) m = std::max (m, (double) std::abs (x[(size_t) i])); return 20 * std::log10 (m + 1e-20); }
static int at (double t) { return (int) (t * fs); }
static const int L = 240;   // 5 ms

// comparacion salida/entrada en una ventana (la salida va retrasada L)
static double diffDb (const std::vector<float>& out, const std::vector<float>& in, double t0, double t1)
{ return rmsDb (out, at (t0) + L, at (t1) + L) - rmsDb (in, at (t0), at (t1)); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const int n = at (10.0);

    // 1) en blanco: solo el retraso
    {
        auto s = drums (n, 1); auto p = make(); auto l = s, r = s; runAll (*p, l, r);
        double d = 0; for (int i = L; i < n; ++i) d = std::max (d, (double) std::abs (l[(size_t) i] - s[(size_t) (i - L)]));
        check ("En blanco: identica a la entrada retrasada 5 ms (diferencia maxima)", d < 1e-6, d);
        check ("Latencia comunicada = 5 ms", p->getLatencySamples() == L, p->getLatencySamples());
    }
    // 2) micro de bombo, modo Bombo, umbral automatico, reduccion 40 dB
    {
        auto s = drums (n, 0); auto p = make();
        setP (*p, "gt_drum", 0); setP (*p, "gt_range", 40); setP (*p, "gt_length", 120); setP (*p, "gt_release", 160);
        auto l = s, r = s; runAll (*p, l, r);
        const double thr = p->learnedThreshold();
        check ("Bombo: el umbral automatico se ha aprendido (dB)", thr > -60 && thr < -3, thr);
        double worstAtk = 0, worstBleed = -200;
        for (int k = 2; k < 5; ++k)
        {
            const double t = k * 2.0;
            for (double kt : { 0.0, 1.0 }) worstAtk = std::max (worstAtk, std::abs (peakDb (l, at (t + kt) + L, at (t + kt + 0.01) + L) - peakDb (s, at (t + kt), at (t + kt + 0.01))));
            for (double st : { 0.5 }) worstBleed = std::max (worstBleed, diffDb (l, s, t + st, t + st + 0.08));
        }
        check ("Bombo: el ataque del golpe pasa intacto (peor diferencia de pico, dB)", worstAtk < 0.5, worstAtk);
        check ("Bombo: el sangrado de caja baja al menos 25 dB (peor caso, dB)", worstBleed < -25, worstBleed);
        double maxStep = 0; for (int i = at (2.0); i < at (4.0); ++i) maxStep = std::max (maxStep, (double) std::abs (l[(size_t) i] - l[(size_t) i - 1]) - std::abs (s[(size_t) (i - L)] - s[(size_t) (i - L - 1)]));
        check ("Bombo: la puerta no anade escalones (salto extra maximo entre muestras)", maxStep < 0.02, maxStep);
        check ("Bombo: cuenta los golpes de bombo (unos 3 por compas de 2 s)", p->hits.load() >= 12 && p->hits.load() <= 18, p->hits.load());
    }
    // 3) micro de caja: notas fantasma
    {
        auto s = drums (n, 1);
        auto ghostDiff = [&] (float ghost)
        {
            auto p = make(); setP (*p, "gt_drum", 1); setP (*p, "gt_range", 30); setP (*p, "gt_length", 130); setP (*p, "gt_release", 200); setP (*p, "gt_ghost", ghost);
            auto l = s, r = s; runAll (*p, l, r);
            double w = 0; for (int k = 2; k < 5; ++k) w = std::min (w, diffDb (l, s, k * 2.0 + 0.875, k * 2.0 + 0.875 + 0.05));
            if (ghost > 0) { double pk = 0; for (int k = 2; k < 5; ++k) { const double t = k * 2.0 + 0.875; pk = std::max (pk, std::abs (peakDb (l, at (t) + L, at (t + 0.01) + L) - peakDb (s, at (t), at (t + 0.01)))); }
                             check ("Caja con fantasmas: el ataque de la nota fantasma pasa entero (dB)", pk < 1.0, pk); }
            return w;
        };
        const double off = ghostDiff (0), on = ghostDiff (85);
        {   // con fantasmas, el sangrado (charles solo y bombo) debe seguir fuera
            auto p = make(); setP (*p, "gt_drum", 1); setP (*p, "gt_range", 30); setP (*p, "gt_length", 130); setP (*p, "gt_release", 200); setP (*p, "gt_ghost", 85);
            auto l = s, r = s; runAll (*p, l, r);
            double hat = -200, kick = -200;
            for (int k = 2; k < 5; ++k) { hat = std::max (hat, diffDb (l, s, k * 2.0 + 0.25, k * 2.0 + 0.30)); kick = std::max (kick, diffDb (l, s, k * 2.0 + 1.375, k * 2.0 + 1.425)); }
            check ("Caja con fantasmas: el charles solo sigue cortado (peor caso, dB)", hat < -15, hat);
            check ("Caja con fantasmas: el bombo que suena solo sigue cortado (peor caso, dB)", kick < -15, kick);
        }
        check ("Caja sin fantasmas: la nota fantasma se corta (dB)", off < -15, off);
        check ("Caja con fantasmas: la nota fantasma pasa (peor caso, dB)", on > -3, on);
        auto p = make(); setP (*p, "gt_drum", 1); setP (*p, "gt_range", 30);
        auto l = s, r = s; runAll (*p, l, r);
        double snareAtk = 0; for (int k = 2; k < 5; ++k) for (double st : { 0.5, 1.5 }) snareAtk = std::max (snareAtk, std::abs (peakDb (l, at (k * 2.0 + st) + L, at (k * 2.0 + st + 0.01) + L) - peakDb (s, at (k * 2.0 + st), at (k * 2.0 + st + 0.01))));
        check ("Caja: el ataque pasa intacto (dB)", snareAtk < 0.5, snareAtk);
    }
    // 4) quitar sangrado: respeta el ataque y baja los agudos despues
    {
        auto s = drums (n, 1); auto p = make(); setP (*p, "gt_drum", 1); setP (*p, "gt_debleed", 70);
        auto l = s, r = s; runAll (*p, l, r);
        auto hf = [] (const std::vector<float>& x, int a, int b) { dyn::Biquad h1, h2; h1.highPass (8000, fs); h2.highPass (8000, fs); double e = 0; for (int i = 0; i < b; ++i) { const double y = h2.process (h1.process (x[(size_t) i])); if (i >= a) e += y * y; } return 10 * std::log10 (e + 1e-30); };
        double tail = -200, atk = 0;
        for (int k = 2; k < 5; ++k)
        {
            for (double st : { 0.5, 1.5 }) { const double t = k * 2.0 + st;
            tail = std::max (tail, hf (l, at (t + 0.04) + L, at (t + 0.12) + L) - hf (s, at (t + 0.04), at (t + 0.12)));
            atk = std::max (atk, std::abs (peakDb (l, at (t) + L, at (t + 0.004) + L) - peakDb (s, at (t), at (t + 0.004)))); }
        }
        check ("Sangrado: agudos de la cola de la caja bajan al menos 6 dB (peor caso)", tail < -6, tail);
        check ("Sangrado: el ataque se respeta (diferencia de pico, dB)", atk < 1.0, atk);
    }
    // 5) cambiar de tambor en marcha no da clic (fundido)
    {
        std::vector<float> s ((size_t) at (2.0)); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.3 * std::sin (2 * 3.14159265 * 220 * i / fs));
        auto p = make(); auto l = s, r = s;
        juce::MidiBuffer m; double maxD2 = 0;
        for (int pos = 0; pos < (int) s.size(); pos += 480)
        {
            if (pos == at (1.0) - (at (1.0) % 480)) setP (*p, "gt_drum", 4);
            float* chs[2] { l.data() + pos, r.data() + pos }; juce::AudioBuffer<float> b (chs, 2, 480); p->processBlock (b, m);
        }
        for (int i = at (0.5); i < (int) s.size(); ++i) maxD2 = std::max (maxD2, (double) std::abs (l[(size_t) i] - 2 * l[(size_t) i - 1] + l[(size_t) i - 2]));
        const double ref = 0.3 * std::pow (2 * 3.14159265 * 220 / fs, 2);
        // el fundido comun de 5 ms (lineal) ya da unas 5 veces la del seno; el cambio de filtros no debe anadir nada
        check ("Cambio de tambor: sin clic, solo el fundido comun (segunda diferencia / la del seno)", maxD2 < 6.0 * ref, maxD2 / ref);
    }
    // 7) Instancias enlazadas: la puerta de caja aprende el sangrado de la de bombo
    {
        struct PH : juce::AudioPlayHead { int64_t t = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (t); p.setIsPlaying (true); return p; } };
        auto runPair = [&] (bool kickFirst, int group) -> double
        {
            auto snareP = make(), kickP = make();
            PH ph; snareP->setPlayHead (&ph); kickP->setPlayHead (&ph);
            setP (*kickP, "gt_drum", 0); setP (*kickP, "gt_range", 40); setP (*kickP, "gt_link", (float) group);
            setP (*snareP, "gt_drum", 1); setP (*snareP, "gt_range", 30); setP (*snareP, "gt_length", 60); setP (*snareP, "gt_release", 40);   // cierre corto: las ventanas no se pisan
            setP (*snareP, "gt_ghost", 85); setP (*snareP, "gt_link", (float) group);
            const int nn = at (16.0);
            auto sk = drums (nn, 0), ss = drums (nn, 1);
            auto kl = sk, kr = sk, sl = ss, sr = ss;
            juce::MidiBuffer mm;
            for (int pos = 0; pos < nn; pos += 480)
            {
                ph.t = pos;
                const int k = std::min (480, nn - pos);
                float* kc[2] { kl.data() + pos, kr.data() + pos }; float* sc[2] { sl.data() + pos, sr.data() + pos };
                juce::AudioBuffer<float> kb (kc, 2, k), sb (sc, 2, k);
                if (kickFirst) { kickP->processBlock (kb, mm); snareP->processBlock (sb, mm); }
                else           { snareP->processBlock (sb, mm); kickP->processBlock (kb, mm); }
            }
            double worst = -200;   // bombo + charles a la vez en el micro de caja (0 s y 1 s de cada compas), ultimos compases
            for (int bar = 6; bar < 8; ++bar) for (double t : { 0.0, 1.0 }) worst = std::max (worst, diffDb (sl, ss, bar * 2.0 + t, bar * 2.0 + t + 0.05));
            double ghostWorst = 0; for (int bar = 6; bar < 8; ++bar) ghostWorst = std::min (ghostWorst, diffDb (sl, ss, bar * 2.0 + 0.875, bar * 2.0 + 0.925));
            std::printf ("  enlace %s, grupo %d: bombo+charles en la caja %.1f dB, fantasma %.1f dB, sangrado aprendido %d\n",
                         kickFirst ? "bombo primero" : "caja primero", group, worst, ghostWorst, snareP->bleedLearned.load());
            snareP->setPlayHead (nullptr); kickP->setPlayHead (nullptr);
            return group > 0 ? std::max (worst, -ghostWorst > 3 ? 0.0 : -200.0) : worst;
        };
        const double off = runPair (true, 0);
        const double a = runPair (true, 1), b = runPair (false, 2);
        check ("Sin enlace: bombo+charles se cuela como fantasma en la caja (referencia, dB)", off > -15, off);
        check ("Enlazadas (bombo procesado antes): bombo+charles cortado y fantasmas enteros", a < -15, a);
        check ("Enlazadas (caja procesada antes): igual, el orden del DAW no importa", b < -15, b);
    }

    // 8) Cabina con clave enlazada: el bajo se comprime con el bombo de otra pista
    {
        struct PH : juce::AudioPlayHead { int64_t t = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (t); p.setIsPlaying (true); return p; } };
        auto mk = [] { auto p = std::make_unique<cb::CabinaProcessor>(); p->setPlayConfigDetails (2, 2, fs, 480); p->prepareToPlay (fs, 480); return p; };
        auto runKey = [&] (bool senderFirst, float linkRecv) -> std::pair<double, double>
        {
            auto snd = mk(), rcv = mk();
            PH ph; snd->setPlayHead (&ph); rcv->setPlayHead (&ph);
            auto setC = [] (juce::AudioProcessor& p, const juce::String& id, float v) { for (auto* x : p.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (x)) if (r->paramID == id) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
            setC (*snd, "comp_link", 1);                    // envia a 1 (sin comprimir: umbral 0)
            setC (*rcv, "comp_link", linkRecv);             // escucha 1
            setC (*rcv, "cb_thr", -22); setC (*rcv, "cb_ratio", 8);
            const int nn = at (6.0);
            auto kick = drums (nn, 0);
            std::vector<float> bass ((size_t) nn); for (int i = 0; i < nn; ++i) bass[(size_t) i] = (float) (0.05 * std::sin (2 * 3.14159265 * 55.0 * i / fs));   // -26 dBFS: por si solo no comprime
            auto kl = kick, kr = kick, bl = bass, br = bass;
            juce::MidiBuffer mm;
            for (int pos = 0; pos < nn; pos += 480)
            {
                ph.t = pos; const int k = std::min (480, nn - pos);
                float* kc[2] { kl.data() + pos, kr.data() + pos }; float* bc[2] { bl.data() + pos, br.data() + pos };
                juce::AudioBuffer<float> kb (kc, 2, k), bb (bc, 2, k);
                if (senderFirst) { snd->processBlock (kb, mm); rcv->processBlock (bb, mm); } else { rcv->processBlock (bb, mm); snd->processBlock (kb, mm); }
            }
            snd->setPlayHead (nullptr); rcv->setPlayHead (nullptr);
            const int lat = rcv->getLatencySamples();
            auto lvl = [&] (double t0, double t1) { return rmsDb (bl, at (t0) + lat, at (t1) + lat) - rmsDb (bass, at (t0), at (t1)); };
            return { lvl (4.02, 4.10), lvl (4.30, 4.45) };   // justo despues del bombo / entre golpes (antes de la caja)
        };
        auto [onA, offA] = runKey (true, 5);
        auto [onB, offB] = runKey (false, 5);
        auto [onN, offN] = runKey (true, 0);
        std::printf ("  clave enlazada: con el bombo %.1f / entre golpes %.1f dB (emisor antes); %.1f / %.1f (receptor antes); sin enlace %.1f\n", onA, offA, onB, offB, onN);
        check ("Cabina escucha: el bajo baja con cada bombo de la otra pista (dB)", onA < -6, onA);
        check ("Cabina escucha: igual si el DAW procesa antes al receptor (dB)", onB < -6, onB);
        check ("Cabina sin enlace: el bajo solo no se comprime (dB)", onN > -1, onN);
    }

    // 6) Deshacer / rehacer y A/B (comunes a todos los plugins)
    {
        auto p = make(); auto& h = p->presets->history;
        auto* r = p->apvts.getParameter ("gt_range");
        auto gesture = [&] (float real) { r->beginChangeGesture(); r->setValueNotifyingHost (r->convertTo0to1 (real)); r->endChangeGesture(); };
        gesture (20); gesture (35);
        h.undo();
        const float afterUndo = r->convertFrom0to1 (r->getValue());
        h.redo();
        const float afterRedo = r->convertFrom0to1 (r->getValue());
        check ("Deshacer vuelve al valor anterior (20 dB)", std::abs (afterUndo - 20) < 0.01, afterUndo);
        check ("Rehacer recupera el cambio (35 dB)", std::abs (afterRedo - 35) < 0.01, afterRedo);
        p->presets->loadProgram (1);
        const float presetVal = r->convertFrom0to1 (r->getValue());
        h.undo();
        check ("Cargar un preset se deshace de una vez (vuelve a 35 dB)", std::abs (r->convertFrom0to1 (r->getValue()) - 35) < 0.01, r->convertFrom0to1 (r->getValue()));
        h.redo();
        h.switchTo (1); gesture (5);          // B: cambio
        h.switchTo (0);                       // A: vuelve el preset
        const float a = r->convertFrom0to1 (r->getValue());
        h.switchTo (1);
        const float b = r->convertFrom0to1 (r->getValue());
        check ("A/B: A conserva su ajuste", std::abs (a - presetVal) < 0.01, a);
        check ("A/B: B conserva el suyo (5 dB)", std::abs (b - 5) < 0.01, b);
    }
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails;
}
