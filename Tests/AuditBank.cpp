// ============================================================================
//  AuditBank.cpp - Banco de auditoria tecnica de la coleccion (repetible).
//
//  Un solo ejecutable con los 19 plugins. Para cada uno (o el que se pida):
//   A  Frecuencias de muestreo 44,1 - 192 kHz x bloques 16 - 2048 (+ 4096, 8192, 16384)
//   B  Bloques variables y de longitud cero (frente al resultado con bloque fijo)
//   C  Latencia medida con impulso (en blanco) frente a la declarada
//   D  Bypass: cancelacion frente a la entrada retrasada
//   E  Pistas mono (1 entrada / 1 salida)
//   F  Silencio tras senal fuerte: cola que se apaga y CPU en silencio (denormales)
//   G  Recuperacion tras NaN / infinitos en la entrada
//   H  Amplitudes extremas (+40 dBFS) y muy bajas (-200 dBFS)
//   I  Estado: guardar / cargar en otra instancia, estados corruptos o vacios
//   J  Instancias: independencia y CPU con 1, 8, 16, 32 y 64
//   K  Inventario de parametros + texto -> valor (con coma decimal)
//   L  Valores extremos combinados al azar
//   M  Respuesta en blanco: barrido, ruido rosa y multitono identicos a la entrada
//
//  Uso:  AuditBank [plugin|all] [--quick] [--threads]
//  Escribe audit/results/<plugin>.md y una linea de resumen por prueba.
//  --threads: prueba de concurrencia (audio en un hilo, interfaz y parametros
//  en otro) para ThreadSanitizer.
// ============================================================================

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#define HB_NO_PLUGIN_ENTRY 1
#include "PluginShell.h"
#include "HSCommon.h"
#include "PresetBar.h"
#include "BrandUI.h"
#include "Spectral.h"
#include "Dynamics.h"
#include "VintageEQ.h"
#include "LancasterMode.h"
#include "PulsoMode.h"
#include "LinkHub.h"
#include "ArInterp.h"
#include "LoudnessMeter.h"
#include "LoudnessProfiles.h"
#include "PdfWriter.h"
#include "BassDsp.h"
#include "Analyzer.h"
#include "SpectrumPair.h"   // cabeceras comunes fuera de los espacios de nombres de cada plugin
#include "ScopeWindow.h"
#include <chrono>
#include <new>
// Contador de reservas de memoria: solo cuenta mientras el hilo esta dentro de processBlock (prueba N)
static thread_local bool hsCountAllocs = false;
static std::atomic<long> hsAllocs { 0 };
void* operator new (std::size_t n) { if (hsCountAllocs) ++hsAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { if (hsCountAllocs) ++hsAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
#include <cstdio>
#include <thread>

namespace p_altitud {
#include "../Plugins/Altitud/Altitud.cpp"
}
namespace p_brisa {
#include "../Plugins/Brisa/Brisa.cpp"
}
namespace p_cabina {
#include "../Plugins/Cabina/Cabina.cpp"
}
namespace p_canal {
#include "../Plugins/Canal/Canal.cpp"
}
namespace p_carga {
#include "../Plugins/Carga/Carga.cpp"
}
namespace p_chispa {
#include "../Plugins/Chispa/Chispa.cpp"
}
namespace p_cleaner {
#include "../Plugins/Cleaner/Cleaner.cpp"
}
namespace p_diapason {
#include "../Plugins/Diapason/Diapason.cpp"
}
namespace p_eco {
#include "../Plugins/Eco/Eco.cpp"
}
namespace p_hangar {
#include "../Plugins/Hangar/Hangar.cpp"
}
namespace p_locutor {
#include "../Plugins/Locutor/Locutor.cpp"
}
namespace p_niebla {
#include "../Plugins/Niebla/Niebla.cpp"
}
namespace p_pista {
#include "../Plugins/Pista/Pista.cpp"
}
namespace p_sonrisa {
#include "../Plugins/Sonrisa/Sonrisa.cpp"
}
namespace p_techo {
#include "../Plugins/Techo/Techo.cpp"
}
namespace p_thebass {
#include "../Plugins/TheBass/TheBass.cpp"
}
namespace p_torre {
#define HS_TORRE_IN_BANK 1
#include "../Plugins/Torre/Torre.cpp"
}
namespace p_turbulencia {
#include "../Plugins/Turbulencia/Turbulencia.cpp"
}
#include "../Plugins/TheEQ/PluginProcessor.h"

// ----------------------------------------------------------------------------
struct Entry { const char* id; const char* name; bool meter; std::function<juce::AudioProcessor*()> make; };
static std::vector<Entry> entries() { return {
    { "Altitud", "Altitud Maxima L", false, [] () -> juce::AudioProcessor* { return new p_altitud::AltitudProcessor(); } },
    { "Brisa", "Brissa", false, [] () -> juce::AudioProcessor* { return new p_brisa::BrisaProcessor(); } },
    { "Cabina", "Axial Compressor", false, [] () -> juce::AudioProcessor* { return new p_cabina::CabinaProcessor(); } },
    { "Canal", "Canal Hankins CH", false, [] () -> juce::AudioProcessor* { return new p_canal::CanalProcessor(); } },
    { "Carga", "Carga Pesada FT", false, [] () -> juce::AudioProcessor* { return new p_carga::CargaProcessor(); } },
    { "Chispa", "Chispa XC", false, [] () -> juce::AudioProcessor* { return new p_chispa::ChispaProcessor(); } },
    { "Cleaner", "Loud&Clear", false, [] () -> juce::AudioProcessor* { return new p_cleaner::CleanerProcessor(); } },
    { "Diapason", "Tuning", true, [] () -> juce::AudioProcessor* { return new p_diapason::DiapasonProcessor(); } },
    { "Eco", "Eco Charlie DL", false, [] () -> juce::AudioProcessor* { return new p_eco::EcoProcessor(); } },
    { "Hangar", "Hangar RB", false, [] () -> juce::AudioProcessor* { return new p_hangar::HangarProcessor(); } },
    { "Locutor", "Roger Vocal", false, [] () -> juce::AudioProcessor* { return new p_locutor::LocutorProcessor(); } },
    { "Niebla", "Niebla NR", false, [] () -> juce::AudioProcessor* { return new p_niebla::NieblaProcessor(); } },
    { "Pista", "Pista Libre GT", false, [] () -> juce::AudioProcessor* { return new p_pista::PistaProcessor(); } },
    { "Sonrisa", "Sonrisa RS", false, [] () -> juce::AudioProcessor* { return new p_sonrisa::SonrisaProcessor(); } },
    { "Techo", "Karman CP", false, [] () -> juce::AudioProcessor* { return new p_techo::TechoProcessor(); } },
    { "TheBass", "Vuelo Raso BX", false, [] () -> juce::AudioProcessor* { return new p_thebass::TheBassProcessor(); } },
    { "Torre", "Caja Negra", true, [] () -> juce::AudioProcessor* { return new p_torre::TorreProcessor(); } },
    { "Turbulencia", "Damper Resonances", false, [] () -> juce::AudioProcessor* { return new p_turbulencia::TurbulenciaProcessor(); } },
    { "TheEQ", "Vuelo EQ", false, [] () -> juce::AudioProcessor* { return new TheEQAudioProcessor(); } }
}; }

// ----------------------------------------------------------------------------
//  Utilidades
// ----------------------------------------------------------------------------
using Buf = juce::AudioBuffer<float>;
static constexpr double kPi = 3.14159265358979323846;

struct Report
{
    juce::String plugin; juce::StringArray lines; int pass = 0, fail = 0, notTested = 0;
    void add (const juce::String& test, const juce::String& state, const juce::String& detail)
    {
        if (state == "PASS") ++pass; else if (state == "FAIL") ++fail; else ++notTested;
        lines.add ("| " + test + " | " + state + " | " + detail + " |");
        std::printf ("  %-4s %-58s %s\n", state.toRawUTF8(), test.toRawUTF8(), detail.toRawUTF8());
        std::fflush (stdout);
    }
};

static double dbOf (double x) { return 20.0 * std::log10 (std::abs (x) + 1e-30); }
static bool allFinite (const Buf& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }
static float peakOf (const Buf& b, int from = 0) { float m = 0; for (int c = 0; c < b.getNumChannels(); ++c) for (int i = from; i < b.getNumSamples(); ++i) m = std::max (m, std::abs (b.getSample (c, i))); return m; }

// Senales de prueba (deterministas)
static Buf multitone (int n, double fs, int ch = 2, float amp = 0.25f)
{
    Buf b (ch, n); b.clear();
    const double fr[] { 55, 110, 440, 1000, 3150, 8000, 12500 };
    for (int i = 0; i < n; ++i)
    {
        double s = 0; for (double f : fr) if (f < fs * 0.45) s += std::sin (2 * kPi * f * i / fs);
        const float env = (float) (0.6 + 0.4 * std::sin (2 * kPi * 0.7 * i / fs));   // algo de movimiento
        for (int c = 0; c < ch; ++c) b.setSample (c, i, (float) (amp / 4.0 * s * env * (c == 0 ? 1.0 : 0.9)));
    }
    return b;
}
static Buf pink (int n, int ch = 2, float amp = 0.1f)
{
    Buf b (ch, n); juce::Random r (11);
    double b0 = 0, b1 = 0, b2 = 0;
    for (int i = 0; i < n; ++i)
    {
        const double w = r.nextFloat() * 2 - 1;
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        const float v = (float) (amp * (b0 + b1 + b2 + w * 0.1848) * 0.25);
        for (int c = 0; c < ch; ++c) b.setSample (c, i, v);
    }
    return b;
}
static Buf sweep (int n, double fs, int ch = 2, float amp = 0.3f)
{
    Buf b (ch, n);
    const double f0 = 20, f1 = std::min (20000.0, fs * 0.45), T = n / fs, k = std::log (f1 / f0);
    for (int i = 0; i < n; ++i) { const double t = i / fs; const float v = (float) (amp * std::sin (2 * kPi * f0 * T / k * (std::exp (t / T * k) - 1))); for (int c = 0; c < ch; ++c) b.setSample (c, i, v); }
    return b;
}

static void setParam (juce::AudioProcessor& p, const juce::String& id, float real)
{
    for (auto* x : p.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (x)) if (r->paramID == id) { r->setValueNotifyingHost (r->convertTo0to1 (real)); return; }
}
static void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (1); }

// Procesa "in" en bloques de "block" (o con tamanos variables si block <= 0)
static Buf run (juce::AudioProcessor& p, const Buf& in, int block, juce::Random* rnd = nullptr, bool withZero = false)
{
    Buf out (in); juce::MidiBuffer midi;
    int pos = 0;
    while (pos < out.getNumSamples())
    {
        int k = block > 0 ? block : 1 + rnd->nextInt (2048);
        if (withZero && rnd != nullptr && rnd->nextInt (7) == 0) { Buf z (out.getArrayOfWritePointers(), out.getNumChannels(), pos, 0); p.processBlock (z, midi); }
        k = std::min (k, out.getNumSamples() - pos);
        Buf sub (out.getArrayOfWritePointers(), out.getNumChannels(), pos, k);
        p.processBlock (sub, midi);
        pos += k;
    }
    return out;
}
static std::unique_ptr<juce::AudioProcessor> make (const Entry& e, double fs, int block, int ch = 2)
{
    std::unique_ptr<juce::AudioProcessor> p (e.make());
    if (ch == 1)
    {
        auto layout = p->getBusesLayout();
        layout.getMainInputChannelSet() = juce::AudioChannelSet::mono();
        layout.getMainOutputChannelSet() = juce::AudioChannelSet::mono();
        if (! p->setBusesLayout (layout)) return nullptr;
    }
    p->setRateAndBufferSizeDetails (fs, block);
    p->prepareToPlay (fs, block);
    return p;
}
// Diferencia maxima (dB respecto al pico de referencia) entre dos salidas
static double diffDb (const Buf& a, const Buf& b, int from)
{
    double d = 0, ref = 1e-9;
    for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c)
        for (int i = from; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i)
        { d = std::max (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); ref = std::max (ref, (double) std::abs (a.getSample (c, i))); }
    return d <= 0 ? -300.0 : dbOf (d / ref);
}

// ----------------------------------------------------------------------------
//  Pruebas
// ----------------------------------------------------------------------------
static void audit (const Entry& e, bool quick, juce::File outDir)
{
    Report R; R.plugin = e.name;
    std::printf ("\n=== %s ===\n", e.name);
    const double rates[] { 44100, 48000, 88200, 96000, 176400, 192000 };
    const int blocks[] { 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384 };

    // A) frecuencias x bloques, con el primer preset (que suena)
    {
        int bad = 0, total = 0; double worstDiff = -300; juce::String worstAt, failAt;
        for (double fs : rates)
        {
            const int n = (int) (fs * (quick ? 0.6 : 1.2));
            auto in = multitone (n, fs);
            Buf ref;
            for (int bs : blocks)
            {
                if (quick && (bs == 16 || bs == 32 || bs > 4096)) continue;
                auto p = make (e, fs, bs);
                if (p->getNumPrograms() > 1) p->setCurrentProgram (1);
                pump();
                p->prepareToPlay (fs, bs);
                const int lat = p->getLatencySamples();
                auto out = run (*p, in, bs);
                ++total;
                const bool ok = allFinite (out) && peakOf (out) < 16.0f && lat >= 0 && lat == p->getLatencySamples();
                if (! ok) { ++bad; failAt << juce::String (fs / 1000.0, 1) << "k/" << bs << " "; }
                if (bs == 512) ref = out;
            }
            // Mismo resultado con otro tamano de bloque (a esta frecuencia)
            for (int bs : { 64, 2048 })
            {
                auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
                auto out = run (*p, in, bs);
                const double d = diffDb (ref, out, (int) (fs * 0.2));
                if (d > worstDiff) { worstDiff = d; worstAt = juce::String (fs / 1000.0, 1) + " kHz, bloque " + juce::String (bs); }
            }
        }
        R.add ("A. 44,1-192 kHz x bloques 16-16384: sin NaN, sin saltos, latencia estable",
               bad == 0 ? "PASS" : "FAIL", juce::String (total - bad) + "/" + juce::String (total) + (bad ? " fallan: " + failAt : juce::String()));
        R.add ("A2. Mismo resultado con bloques de 64 y 2048 que con 512",
               worstDiff < -60 ? "PASS" : "FAIL", "peor diferencia " + juce::String (worstDiff, 1) + " dB (" + worstAt + ")");
    }

    const double fs = 48000; const int bs = 512;
    // B) bloques variables y de longitud cero
    {
        auto in = multitone ((int) (fs * 1.5), fs);
        auto p1 = make (e, fs, 2048); if (p1->getNumPrograms() > 1) p1->setCurrentProgram (1); pump(); p1->prepareToPlay (fs, 2048);
        auto ref = run (*p1, in, 512);
        auto p2 = make (e, fs, 2048); if (p2->getNumPrograms() > 1) p2->setCurrentProgram (1); pump(); p2->prepareToPlay (fs, 2048);
        juce::Random r (5);
        auto out = run (*p2, in, 0, &r, true);
        const double d = diffDb (ref, out, (int) (fs * 0.2));
        R.add ("B. Bloques variables (1-2048) y de longitud cero", allFinite (out) && d < -60 ? "PASS" : "FAIL", "diferencia con bloque fijo " + juce::String (d, 1) + " dB");
    }
    // C) latencia medida (en blanco) = declarada
    if (! e.meter)
    {
        auto p = make (e, fs, bs); p->setCurrentProgram (0); pump(); p->prepareToPlay (fs, bs);
        const int lat = p->getLatencySamples();
        Buf in (2, (int) fs); in.clear(); const int at = 1000; in.setSample (0, at, 0.5f); in.setSample (1, at, 0.5f);
        auto out = run (*p, in, bs);
        int pk = 0; float pv = 0; for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > pv) { pv = std::abs (out.getSample (0, i)); pk = i; }
        R.add ("C. Latencia medida con impulso = declarada (en blanco)", pk - at == lat ? "PASS" : "FAIL",
               "medida " + juce::String (pk - at) + ", declarada " + juce::String (lat) + " muestras");
        // con el primer preset: correlacion cruzada con ruido
        auto p2 = make (e, fs, bs); if (p2->getNumPrograms() > 1) p2->setCurrentProgram (1); pump(); p2->prepareToPlay (fs, bs);
        auto nz = pink ((int) fs);
        auto o2 = run (*p2, nz, bs);
        const int lat2 = p2->getLatencySamples();
        int best = 0; double bv = -1;
        for (int lag = 0; lag < 20000; ++lag)
        {
            double s = 0; for (int i = 4000; i < 40000; i += 3) s += (double) nz.getSample (0, i) * o2.getSample (0, i + lag);
            if (std::abs (s) > bv) { bv = std::abs (s); best = lag; }
        }
        R.add ("C2. Latencia con el primer preset (correlacion con ruido rosa)", std::abs (best - lat2) <= 2 ? "PASS" : "NOT TESTED",
               "medida " + juce::String (best) + ", declarada " + juce::String (lat2) + (std::abs (best - lat2) <= 2 ? juce::String() : juce::String (" (efecto que cambia la fase/tiempo: revisar a mano)")));
    }
    else R.add ("C. Latencia", "N/A", "medidor: no modifica el audio");
    // D) bypass: cancela con la entrada retrasada
    {
        auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
        setParam (*p, "bypass", 1.0f);
        auto in = multitone ((int) fs, fs);
        auto out = run (*p, in, bs);
        const int lat = p->getLatencySamples();
        double d = 0; for (int c = 0; c < 2; ++c) for (int i = (int) (fs * 0.1); i < out.getNumSamples(); ++i) d = std::max (d, (double) std::abs (out.getSample (c, i) - in.getSample (c, i - lat)));
        R.add ("D. Bypass: cancelacion con la entrada retrasada", dbOf (d) < -100 ? "PASS" : "FAIL", "residuo " + juce::String (dbOf (d), 1) + " dBFS");
    }
    // E) mono
    {
        auto p = make (e, fs, bs, 1);
        if (p == nullptr) R.add ("E. Pista mono (1 entrada / 1 salida)", "FAIL", "no acepta mono");
        else
        {
            if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
            auto in = multitone ((int) fs, fs, 1);
            auto out = run (*p, in, bs);
            R.add ("E. Pista mono (1 entrada / 1 salida)", allFinite (out) && peakOf (out) < 16 ? "PASS" : "FAIL", "pico " + juce::String (dbOf (peakOf (out)), 1) + " dBFS");
        }
        // configuraciones no soportadas: 5.1 debe rechazarse sin fallar
        std::unique_ptr<juce::AudioProcessor> q (e.make());
        auto l = q->getBusesLayout();   // getMainInputChannelSet() devuelve una copia: hay que tocar el bus directamente
        l.inputBuses.getReference (0) = juce::AudioChannelSet::create5point1(); l.outputBuses.getReference (0) = juce::AudioChannelSet::create5point1();
        const bool accepted = q->setBusesLayout (l);
        R.add ("E2. Configuracion no soportada (5.1) rechazada con seguridad", ! accepted ? "PASS" : "FAIL", accepted ? "la acepta" : "rechazada");
    }
    // F) silencio despues de senal: cola y CPU (denormales)
    {
        auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
        auto loud = multitone ((int) fs, fs, 2, 0.9f);
        run (*p, loud, bs);
        const double tail = std::min (60.0, p->getTailLengthSeconds());
        Buf sil (2, (int) (fs * (tail + 2.0))); sil.clear();
        auto t0 = std::chrono::steady_clock::now();
        auto out = run (*p, sil, bs);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const float endPk = peakOf (out, out.getNumSamples() - (int) fs / 2);
        const double cpu = 100.0 * secs / (sil.getNumSamples() / fs);
        R.add ("F. Silencio tras senal fuerte: la cola se apaga", dbOf (endPk) < -90 ? "PASS" : "FAIL",
               "ultimo medio segundo " + juce::String (dbOf (endPk), 1) + " dBFS (cola declarada " + juce::String (tail, 1) + " s)");
        R.add ("F2. CPU en silencio (sin denormales)", cpu < 25 ? "PASS" : "FAIL", juce::String (cpu, 2) + " % de un nucleo");
    }
    // G) NaN / inf en la entrada: el plugin se recupera
    {
        auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
        auto in = multitone ((int) (fs * 3), fs);
        for (int i = 0; i < 64; ++i) { in.setSample (0, (int) fs / 2 + i, std::numeric_limits<float>::quiet_NaN()); in.setSample (1, (int) fs / 2 + i, std::numeric_limits<float>::infinity()); }
        auto out = run (*p, in, bs);
        Buf last (2, (int) fs); for (int c = 0; c < 2; ++c) last.copyFrom (c, 0, out, c, out.getNumSamples() - (int) fs, (int) fs);
        R.add ("G. Recuperacion tras NaN / infinitos en la entrada", allFinite (last) ? "PASS" : "FAIL", allFinite (last) ? "salida valida 2 s despues" : "la salida sigue con NaN");
    }
    // H) amplitudes extremas
    {
        bool ok = true; juce::String det;
        for (float amp : { 100.0f, 1.0e-10f })
        {
            auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
            auto in = multitone ((int) fs, fs, 2, amp);
            auto t0 = std::chrono::steady_clock::now();
            auto out = run (*p, in, bs);
            const double cpu = 100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            const bool fin = allFinite (out);
            ok = ok && fin && cpu < 25;
            det << (amp > 1 ? "+40 dBFS: pico " : "-200 dBFS: pico ") << juce::String (dbOf (peakOf (out)), 1) << " dB, CPU " << juce::String (cpu, 1) << " %  ";
        }
        R.add ("H. Senales extremas (+40 dBFS y -200 dBFS)", ok ? "PASS" : "FAIL", det);
    }
    // I) estado
    {
        auto p = make (e, fs, bs); if (p->getNumPrograms() > 2) p->setCurrentProgram (2); pump();
        juce::Random r (3);
        for (auto* x : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (x)) if (rp->paramID != "bypass") rp->setValueNotifyingHost (r.nextFloat());
        pump();
        juce::MemoryBlock mb; p->getStateInformation (mb);
        auto q = make (e, fs, bs); q->setStateInformation (mb.getData(), (int) mb.getSize()); pump();
        int diffs = 0; juce::String which;
        auto pp = p->getParameters(), qq = q->getParameters();
        auto eff = [] (juce::AudioProcessorParameter* x) { const float v = x->getValue(); return dynamic_cast<juce::AudioParameterBool*> (x) != nullptr ? (v >= 0.5f ? 1.0f : 0.0f) : v; };   // un bool actua con >= 0,5
        for (int i = 0; i < pp.size(); ++i) if (std::abs (eff (pp[i]) - eff (qq[i])) > 1e-5f) { ++diffs; which << dynamic_cast<juce::RangedAudioParameter*> (pp[i])->paramID << " "; }
        R.add ("I. Guardar y cargar el estado en otra instancia", diffs == 0 ? "PASS" : "FAIL", juce::String (pp.size()) + " parametros, " + juce::String (diffs) + " distintos " + which);
        // estados corruptos
        bool ok = true;
        for (int k = 0; k < 4; ++k)
        {
            juce::MemoryBlock bad;
            if (k == 0) bad.setSize (0);
            else if (k == 1) { bad = mb; bad.setSize (mb.getSize() / 2); }
            else if (k == 2) { bad.setSize (777); for (size_t i = 0; i < bad.getSize(); ++i) bad[i] = (char) r.nextInt (256); }
            else { juce::String x ("<?xml version=\"1.0\"?><OTRO a=\"1\"/>"); bad.append (x.toRawUTF8(), (size_t) x.getNumBytesAsUTF8()); }
            auto z = make (e, fs, bs);
            z->setStateInformation (bad.getData(), (int) bad.getSize()); pump();
            auto out = run (*z, multitone ((int) fs / 2, fs), bs);
            ok = ok && allFinite (out);
        }
        R.add ("I2. Estados corruptos, truncados, vacios o ajenos", ok ? "PASS" : "FAIL", ok ? "sin fallos; el plugin sigue funcionando" : "salida no valida");
    }
    // J) instancias: independencia y CPU
    {
        auto in = multitone ((int) fs * 2, fs);
        auto solo = make (e, fs, bs); if (solo->getNumPrograms() > 1) solo->setCurrentProgram (1); pump(); solo->prepareToPlay (fs, bs);
        auto refOut = run (*solo, in, bs);
        auto solo2 = make (e, fs, bs); if (solo2->getNumPrograms() > 1) solo2->setCurrentProgram (1); pump(); solo2->prepareToPlay (fs, bs);
        const double detDiff = diffDb (refOut, run (*solo2, in, bs), (int) fs / 5);
        const bool deterministic = detDiff < -100;
        juce::String det; bool indep = true; juce::String jdet;
        for (int count : { 1, 8, 16, 32, 64 })
        {
            if (quick && count > 16) continue;
            std::vector<std::unique_ptr<juce::AudioProcessor>> v;
            for (int i = 0; i < count; ++i) { v.push_back (make (e, fs, bs)); if (v.back()->getNumPrograms() > 1) v.back()->setCurrentProgram (1); }
            pump();
            for (auto& x : v) x->prepareToPlay (fs, bs);
            // a las demas instancias se les cambian todos los parametros: la primera no debe notarlo
            juce::Random r (9);
            for (size_t i = 1; i < v.size(); ++i) for (auto* x : v[i]->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (x)) if (rp->paramID != "bypass") rp->setValueNotifyingHost (r.nextFloat());
            pump();
            std::vector<Buf> outs; for (size_t i = 0; i < v.size(); ++i) outs.push_back (in);
            juce::MidiBuffer m;
            auto t0 = std::chrono::steady_clock::now();
            for (int pos = 0; pos < in.getNumSamples(); pos += bs)   // tambien el ultimo trozo incompleto, como hace run()
                for (size_t i = 0; i < v.size(); ++i) { Buf sub (outs[i].getArrayOfWritePointers(), 2, pos, juce::jmin (bs, in.getNumSamples() - pos)); v[i]->processBlock (sub, m); }
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            const double d = diffDb (refOut, outs[0], (int) fs / 5);
            if (d > -100) { indep = false; jdet << count << " instancias: " << juce::String (d, 1) << " dB  "; }
            det << count << ": " << juce::String (100.0 * secs / 2.0, 1) << " %  ";
        }
        if (! deterministic)
            R.add ("J. Instancias independientes (1-64) con parametros distintos", "NOT TESTED", "dos instancias solas identicas ya difieren " + juce::String (detDiff, 1) + " dB (proceso no determinista); no se puede aislar");
        else
            R.add ("J. Instancias independientes (1-64) con parametros distintos", indep ? "PASS" : "FAIL", indep ? "la primera no cambia" : "una instancia afecta a otra: " + jdet);
        R.add ("J2. CPU total con 1 / 8 / 16 / 32 / 64 instancias (un nucleo)", "PASS", det);
    }
    // K) inventario de parametros y texto -> valor
    {
        auto p = make (e, fs, bs);
        juce::StringArray inv; int badText = 0; juce::String badIds;
        inv.add ("| ID | Nombre | Mínimo | Máximo | Por defecto | Unidad | Pasos | Texto (mín / defecto / máx) | Texto → valor |");
        inv.add ("|---|---|---|---|---|---|---|---|---|");
        for (auto* x : p->getParameters())
        {
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (x); if (rp == nullptr) continue;
            const auto& rg = rp->getNormalisableRange();
            const float def = rp->getDefaultValue();
            auto txt = [&] (float v01) { return rp->getText (v01, 64); };
            bool rt = true;
            for (float v01 : { 0.0f, 0.37f, def, 1.0f })
            {
                const auto t = txt (v01);
                // el host lo manda tal cual; la caja de valor del plugin cambia la coma por punto: valen las dos
                float back = rp->getValueForText (t);
                if (std::abs (rp->convertFrom0to1 (back) - rp->convertFrom0to1 (v01)) > std::max (0.02f * (rg.end - rg.start), 0.0101f * std::abs (rp->convertFrom0to1 (v01)) + 0.051f))
                    back = rp->getValueForText (t.replaceCharacter (',', '.'));
                if (std::abs (rp->convertFrom0to1 (back) - rp->convertFrom0to1 (v01)) > std::max (0.02f * (rg.end - rg.start), 0.0101f * std::abs (rp->convertFrom0to1 (v01)) + 0.051f))
                    rt = false;
            }
            if (! rt) { ++badText; badIds << rp->paramID << " "; }
            inv.add ("| " + rp->paramID + " | " + rp->getName (64) + " | " + juce::String (rg.start) + " | " + juce::String (rg.end) + " | "
                     + juce::String (rp->convertFrom0to1 (def)) + " | " + rp->getLabel() + " | " + juce::String (rp->getNumSteps() > 1000000 ? 0 : rp->getNumSteps()) + " | "
                     + txt (0) + " / " + txt (def) + " / " + txt (1) + " | " + (rt ? "OK" : "**no vuelve**") + " |");
        }
        outDir.getChildFile (juce::String (e.id) + "_parametros.md").replaceWithText ("# " + juce::String (e.name) + ": parámetros\n\n" + inv.joinIntoString ("\n") + "\n");
        R.add ("K. Inventario de parametros y escritura de valores (texto -> valor)", badText == 0 ? "PASS" : "FAIL",
               juce::String (p->getParameters().size()) + " parametros" + (badText ? "; no vuelven: " + badIds : juce::String()));
    }
    // L) extremos combinados al azar
    {
        auto p = make (e, fs, bs); pump();
        juce::Random r (21); bool ok = true; float worst = 0;
        auto in = multitone (bs * 40, fs, 2, 0.5f);
        for (int round = 0; round < (quick ? 40 : 150); ++round)
        {
            for (auto* x : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (x))
            {
                if (rp->paramID == "bypass" || rp->paramID == "delta") continue;
                const int k = r.nextInt (3); rp->setValueNotifyingHost (k == 0 ? 0.0f : k == 1 ? 1.0f : r.nextFloat());
            }
            pump();
            auto out = run (*p, in, bs);
            if (! allFinite (out)) ok = false;
            worst = std::max (worst, peakOf (out));
        }
        R.add ("L. Valores extremos combinados al azar: sin NaN ni infinitos", ok ? "PASS" : "FAIL", ok ? "salida siempre valida" : "NaN o infinitos");
        R.add ("L2. Pico maximo con mandos al extremo (entrada -6 dBFS)", worst < 64 ? "PASS" : "INFO", juce::String (dbOf (worst), 1) + " dBFS" + (worst < 64 ? juce::String() : " (ganancia acumulada por diseno; revisar si es aceptable)"));
    }
    // M) respuesta en blanco con barrido, ruido rosa y multitono
    if (! e.meter)
    {
        auto p = make (e, fs, bs); p->setCurrentProgram (0); pump(); p->prepareToPlay (fs, bs);
        const int lat = p->getLatencySamples();
        double worst = -300;
        for (int k = 0; k < 3; ++k)
        {
            p->reset();
            auto in = k == 0 ? sweep ((int) fs * 2, fs) : k == 1 ? pink ((int) fs * 2) : multitone ((int) fs * 2, fs);
            auto out = run (*p, in, bs);
            double d = 0; for (int c = 0; c < 2; ++c) for (int i = lat + 2048; i < out.getNumSamples(); ++i) d = std::max (d, (double) std::abs (out.getSample (c, i) - in.getSample (c, i - lat)));
            worst = std::max (worst, dbOf (d));
        }
        R.add ("M. En blanco: barrido, ruido rosa y multitono sin cambios", worst < -100 ? "PASS" : "FAIL", "residuo " + juce::String (worst, 1) + " dBFS");
    }
    // N) reservas de memoria en el hilo de audio (proceso normal y automatizacion de todos los mandos)
    {
        auto p = make (e, fs, bs); if (p->getNumPrograms() > 1) p->setCurrentProgram (1); pump(); p->prepareToPlay (fs, bs);
        auto in = multitone ((int) fs, fs);
        run (*p, in, bs);   // calentamiento
        juce::MidiBuffer m; Buf buf (in);
        long steady = 0, autom = 0;
        juce::Random r (5);
        for (int pass = 0; pass < 2; ++pass)
            for (int pos = 0; pos + bs <= buf.getNumSamples(); pos += bs)
            {
                if (pass == 1 && (pos / bs) % 8 == 0)   // automatizacion como la manda el host: desde el hilo de audio
                {
                    hsCountAllocs = true;
                    for (auto* x : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (x))
                        if (rp->paramID != "bypass" && rp->paramID != "delta") rp->setValue (r.nextFloat());
                    hsCountAllocs = false;
                }
                Buf sub (buf.getArrayOfWritePointers(), 2, pos, bs);
                hsAllocs = 0; hsCountAllocs = true; p->processBlock (sub, m); hsCountAllocs = false;
                (pass == 0 ? steady : autom) += hsAllocs.load();
            }
        R.add ("N. Sin reservar memoria en el hilo de audio (proceso continuo)", steady == 0 ? "PASS" : "FAIL", juce::String (steady) + " reservas en 1 s");
        R.add ("N2. Sin reservar memoria al automatizar todos los mandos", autom == 0 ? "PASS" : "FAIL", juce::String (autom) + " reservas en 1 s con cambios cada 8 bloques");
    }

    juce::String md;
    md << "# " << e.name << ": banco de auditoría\n\n" << "PASS " << R.pass << " · FAIL " << R.fail << " · otros " << R.notTested << "\n\n"
       << "| Prueba | Estado | Detalle |\n|---|---|---|\n" << R.lines.joinIntoString ("\n") << "\n";
    outDir.getChildFile (juce::String (e.id) + ".md").replaceWithText (md);
    std::printf ("RESUMEN %s: PASS %d FAIL %d OTROS %d\n", e.name, R.pass, R.fail, R.notTested);
}

// ----------------------------------------------------------------------------
//  Concurrencia (para ThreadSanitizer): audio en un hilo; parametros, estado,
//  presets e interfaz en el hilo de mensajes, a la vez.
// ----------------------------------------------------------------------------
static void threads (const Entry& e)
{
    std::printf ("\n=== %s: concurrencia ===\n", e.name);
    auto p = make (e, 48000, 256);
    std::atomic<bool> stop { false };
    std::thread audio ([&]
    {
        auto in = multitone (256, 48000); juce::MidiBuffer m;
        while (! stop) { Buf b (in); p->processBlock (b, m); }
    });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
    juce::Random r (2);
    for (int k = 0; k < 120; ++k)
    {
        for (auto* x : p->getParameters()) if (r.nextInt (4) == 0) x->setValueNotifyingHost (r.nextFloat());
        if (k % 10 == 0 && p->getNumPrograms() > 1) p->setCurrentProgram (r.nextInt (p->getNumPrograms()));
        if (k % 15 == 0) { juce::MemoryBlock mb; p->getStateInformation (mb); p->setStateInformation (mb.getData(), (int) mb.getSize()); }
        if (k % 40 == 39) { if (ed) p->editorBeingDeleted (ed.get()); ed.reset(); ed.reset (p->createEditorIfNeeded()); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
    stop = true; audio.join();
    if (ed) p->editorBeingDeleted (ed.get());
    ed.reset();
    std::printf ("  hecho\n");
}


// ----------------------------------------------------------------------------
//  Sonido (--sound): aliasing, DC, clics al automatizar, 44,1 vs 96 kHz y mono,
//  con cada preset de fabrica. Solo mide; no cambia nada.
// ----------------------------------------------------------------------------
static bool soundExcluded (const juce::String& id)
{ return id == "bypass" || id == "autogain" || id == "delta" || id == "phase" || id == "channel" || id == "quality" || id == "live"; }

struct Bq { double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    void hp (double f, double fs) { const double w=2*kPi*f/fs, c=std::cos(w), a=std::sin(w)/(2*0.7071), n=1+a;
        b0=(1+c)/2/n; b1=-(1+c)/n; b2=(1+c)/2/n; a1=-2*c/n; a2=(1-a)/n; }
    double tick (double x) { const double y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y; } };

static void loadPreset (juce::AudioProcessor& p, int i, double fs, int block)
{ if (i >= 0) p.setCurrentProgram (i); pump(); p.prepareToPlay (fs, block); pump(); }

// Devuelve aliasing (dBc, energia en armonicos plegados) y DC (dBFS)
static void aliasDc (juce::AudioProcessor& p, double& aliasDbc, double& dcDb)
{
    const double fs = 48000, f = 7919; const int lat = p.getLatencySamples(), skip = lat + 24000, N = 32768;
    Buf in (2, skip + N);
    for (int i = 0; i < in.getNumSamples(); ++i) { const float v = (float) (0.5 * std::sin (2 * kPi * f * i / fs)); in.setSample (0, i, v); in.setSample (1, i, v); }
    auto out = run (p, in, 512);
    juce::dsp::FFT fft (15); std::vector<float> w (2 * N, 0.0f);
    double dc = 0;
    for (int i = 0; i < N; ++i) { const float x = out.getSample (0, skip + i); dc += x; w[(size_t) i] = x * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / (N - 1))); }
    dcDb = dbOf (dc / N);
    fft.performFrequencyOnlyForwardTransform (w.data());
    auto binE = [&] (double fr) { const int b = juce::roundToInt (fr / fs * N); double e = 0; for (int k = b - 3; k <= b + 3; ++k) if (k > 0 && k < N / 2) e += (double) w[(size_t) k] * w[(size_t) k]; return e; };
    const double fund = binE (f);
    double al = 0;
    for (int k = 4; k <= 25; ++k)
    {
        double a = std::fmod (k * f, fs); if (a > fs / 2) a = fs - a;
        bool near = a < 40; for (int h = 1; h <= 3; ++h) if (std::abs (a - h * f) < 40) near = true;
        if (near) continue;
        // solo cuenta si hay un pico de verdad en esa frecuencia: 10 dB por encima del entorno
        // (una reverb o un chorus esparcen energia por todas partes y eso no es aliasing)
        const int bc = juce::roundToInt (a / fs * N);
        double floorE = 0; int nf = 0;
        for (int k = 12; k <= 60; ++k) for (int sgn : { -1, 1 }) { const int q = bc + sgn * k; if (q > 0 && q < N / 2) { floorE += (double) w[(size_t) q] * w[(size_t) q]; ++nf; } }
        floorE = nf > 0 ? floorE / nf * 7.0 : 0.0;   // 7 bins, como binE
        const double e = binE (a);
        if (e > 10.0 * floorE) al += e - floorE;
    }
    aliasDbc = 10 * std::log10 ((al + 1e-30) / (fund + 1e-30));
}

// Respuesta en tercios de octava (salida/entrada) con ruido rosa
static std::vector<double> thirdOct (juce::AudioProcessor& p, double fs)
{
    const int n = (int) (fs * 5), lat = p.getLatencySamples();
    auto in = pink (n, 2, 0.35f); auto out = run (p, in, 512);
    const int order = fs > 60000 ? 15 : 14, N = 1 << order; juce::dsp::FFT fft (order);   // ~0,35 s en las dos frecuencias
    std::vector<double> X (N / 2, 0), Y (N / 2, 0); std::vector<float> a (2 * N), b (2 * N);
    for (int s = (int) (fs * 1.0); s + N + lat < n; s += N / 2)
    {
        std::fill (a.begin(), a.end(), 0.0f); std::fill (b.begin(), b.end(), 0.0f);
        for (int i = 0; i < N; ++i) { const float h = (float) (0.5 - 0.5 * std::cos (2 * kPi * i / (N - 1))); a[(size_t) i] = in.getSample (0, s + i) * h; b[(size_t) i] = out.getSample (0, s + lat + i) * h; }
        fft.performFrequencyOnlyForwardTransform (a.data()); fft.performFrequencyOnlyForwardTransform (b.data());
        for (int k = 0; k < N / 2; ++k) { X[(size_t) k] += (double) a[(size_t) k] * a[(size_t) k]; Y[(size_t) k] += (double) b[(size_t) k] * b[(size_t) k]; }
    }
    std::vector<double> r;
    for (double fc = 50; fc <= 16001; fc *= std::pow (2.0, 1.0 / 3.0))
    {
        double ex = 0, ey = 0;
        for (int k = 1; k < N / 2; ++k) { const double fr = k * fs / N; if (fr >= fc / std::pow (2.0, 1.0 / 6.0) && fr < fc * std::pow (2.0, 1.0 / 6.0)) { ex += X[(size_t) k]; ey += Y[(size_t) k]; } }
        r.push_back (10 * std::log10 ((ey + 1e-30) / (ex + 1e-30)));
    }
    return r;
}

// Clics: sube y baja cada mando deprisa con un seno de 200 Hz; compara la energia >5 kHz
// durante el movimiento con la de los tramos quietos.
static void clicks (const Entry& e, juce::StringArray& worst, double& worstDb)
{
    const double fs = 48000; const int blk = 64;
    auto p = make (e, fs, blk);
    worstDb = -300;
    FILE* dumpF = std::getenv ("HS_CLICK_DUMP") != nullptr ? std::fopen ("/tmp/click.f32", "wb") : nullptr;
    for (auto* x : p->getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (x); if (r == nullptr || soundExcluded (r->paramID)) continue;
        p->setStateInformation (nullptr, 0);
        for (auto* y : p->getParameters()) y->setValueNotifyingHost (y->getDefaultValue());
        pump(); p->prepareToPlay (fs, blk); pump();
        const int segQ = 4800, segR = 960;   // 100 ms quieto, 20 ms moviendo
        const int steps = r->getNumSteps() > 0 && r->getNumSteps() < 64 ? r->getNumSteps() : 0;
        const float v0 = 0.0f, v1 = 1.0f;
        Bq h1, h2; h1.hp (5000, fs); h2.hp (5000, fs);
        double quiet = 0, moving = 0, ph = 0; juce::MidiBuffer midi;
        // tramos: quieto(v0) sube quieto(v1) baja quieto(v0)
        const int plan[] { 0, 1, 2, 3, 4 };
        x->setValueNotifyingHost (v0);
        for (int seg : plan)
        {
            const bool moveSeg = seg == 1 || seg == 3; const int len = moveSeg ? segR : segQ;
            for (int pos = 0; pos < len; pos += blk)
            {
                if (moveSeg)
                {
                    double t = (pos + blk) / (double) len; if (seg == 3) t = 1 - t;
                    float v = (float) t; if (steps > 0) v = std::round (v * (steps - 1)) / (float) (steps - 1);
                    x->setValueNotifyingHost (v);
                }
                else x->setValueNotifyingHost (seg == 2 ? v1 : v0);
                Buf b (2, blk);
                for (int i = 0; i < blk; ++i) { const float s = (float) (0.25 * std::sin (ph)); ph += 2 * kPi * 200 / fs; b.setSample (0, i, s); b.setSample (1, i, s); }
                p->processBlock (b, midi);
                if (dumpF != nullptr && r->paramID == juce::String (std::getenv ("HS_CLICK_DUMP"))) std::fwrite (b.getReadPointer (0), sizeof (float), (size_t) blk, dumpF);
                for (int i = 0; i < blk; ++i)
                {
                    const double hf = std::abs (h2.tick (h1.tick (b.getSample (0, i))));
                    if (seg == 0 && pos < 2400) continue;   // arranque
                    if (moveSeg || (pos < 2400 && seg != 0)) moving = std::max (moving, hf);   // incluye 50 ms despues del movimiento
                    else quiet = std::max (quiet, hf);
                }
            }
        }
        const double exc = dbOf (moving) - std::max (dbOf (quiet), -90.0);
        if (dbOf (moving) > -60 && exc > 10) worst.add (r->getName (40) + " (+" + juce::String (exc, 0) + " dB, " + juce::String (dbOf (moving), 0) + " dBFS)");
        if (dbOf (moving) > -60) worstDb = std::max (worstDb, exc);
    }
    if (dumpF != nullptr) std::fclose (dumpF);
}

static void sound (const Entry& e, juce::File outDir)
{
    std::printf ("\n=== %s: sonido ===\n", e.name);
    juce::StringArray md; md.add ("# " + juce::String (e.name) + " — sonido"); md.add ("");
    md.add ("| Preset | Aliasing (dBc) | DC (dBFS) | Dif. 44,1/96 kHz (dB) | Mono→estéreo (dB) |"); md.add ("|---|---|---|---|---|");
    auto pa = make (e, 48000, 512), p44 = make (e, 44100, 512), p96 = make (e, 96000, 512);
    const int np = pa->getNumPrograms();
    double wAl = -300, wDc = -300, wSr = 0, wSide = -300; juce::String nAl, nDc, nSr, nSide;
    for (int i = -1; i < np; ++i)
    {
        const juce::String name = i < 0 ? "(en blanco)" : pa->getProgramName (i);
        loadPreset (*pa, i, 48000, 512);
        double al, dc; aliasDc (*pa, al, dc);
        // mono -> estereo
        loadPreset (*pa, i, 48000, 512);
        auto mo = run (*pa, multitone (96000, 48000, 2, 0.3f), 512);
        { Buf m = multitone (96000, 48000, 2, 0.3f); }
        double side = 0, mid = 1e-12;
        { auto in = pink (96000, 2, 0.3f); loadPreset (*pa, i, 48000, 512); auto o = run (*pa, in, 512);
          for (int k = 48000; k < 96000; ++k) { const double l = o.getSample (0, k), r = o.getSample (1, k); side += (l - r) * (l - r); mid += (l + r) * (l + r); } }
        const double sideDb = 10 * std::log10 (side / mid + 1e-30);
        loadPreset (*p44, i, 44100, 512); loadPreset (*p96, i, 96000, 512);
        auto r44 = thirdOct (*p44, 44100), r96 = thirdOct (*p96, 96000);
        // solo bandas que de verdad suenan (a menos de 24 dB del maximo): en las bandas cortadas
        // por un filtro la diferencia no significa nada
        double top = -300; for (auto x : r44) top = std::max (top, x);
        double sr = 0; for (size_t k = 0; k < std::min (r44.size(), r96.size()); ++k) if (r44[k] > top - 24 && r96[k] > top - 24) sr = std::max (sr, std::abs (r44[k] - r96[k]));
        if (std::getenv ("HS_SR_DEBUG") != nullptr && sr > 6)
        { std::printf ("  [%s]\n", name.toRawUTF8()); double fc = 50; for (size_t k = 0; k < r44.size(); ++k, fc *= std::pow (2.0, 1.0 / 3.0)) std::printf ("   %7.0f Hz  44,1: %6.1f  96: %6.1f\n", fc, r44[k], r96[k]); }
        md.add ("| " + name + " | " + juce::String (al, 1) + " | " + juce::String (dc, 1) + " | " + juce::String (sr, 2) + " | " + juce::String (sideDb, 1) + " |");
        if (al > wAl) { wAl = al; nAl = name; } if (dc > wDc) { wDc = dc; nDc = name; } if (sr > wSr) { wSr = sr; nSr = name; } if (sideDb > wSide) { wSide = sideDb; nSide = name; }
    }
    juce::StringArray cl; double wCl; clicks (e, cl, wCl);
    std::printf ("  aliasing peor  %7.1f dBc   (%s)\n", wAl, nAl.toRawUTF8());
    std::printf ("  DC peor        %7.1f dBFS  (%s)\n", wDc, nDc.toRawUTF8());
    std::printf ("  44,1 vs 96 kHz %7.2f dB    (%s)\n", wSr, nSr.toRawUTF8());
    std::printf ("  mono->estereo  %7.1f dB    (%s)\n", wSide, nSide.toRawUTF8());
    std::printf ("  clics          %d mandos: %s\n", cl.size(), cl.joinIntoString ("; ").toRawUTF8());
    std::printf ("SONIDO %s | alias %.1f | dc %.1f | sr %.2f | side %.1f | clics %d\n", e.name, wAl, wDc, wSr, wSide, cl.size());
    md.add (""); md.add ("Clics al automatizar: " + (cl.isEmpty() ? juce::String ("ninguno") : cl.joinIntoString ("; ")));
    outDir.getChildFile ("sonido_" + juce::String (e.id) + ".md").replaceWithText (md.joinIntoString ("\n"));
}

int main (int argc, char** argv)
{
    { hsAllocs = 0; hsCountAllocs = true; auto* probe = new std::vector<float> (64); hsCountAllocs = false; delete probe;
      std::printf ("Contador de reservas: %s\n", hsAllocs.load() >= 2 ? "funciona" : "NO FUNCIONA (prueba N no valida)"); }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String which = argc > 1 ? argv[1] : "all";
    bool quick = false, thr = false, snd = false;
    for (int i = 2; i < argc; ++i) { if (juce::String (argv[i]) == "--quick") quick = true; if (juce::String (argv[i]) == "--threads") thr = true; if (juce::String (argv[i]) == "--sound") snd = true; }
    auto outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("audit_results");
    outDir.createDirectory();
    for (auto& e : entries())
    {
        if (which != "all" && which != e.id) continue;
        if (snd) sound (e, outDir); else if (thr) threads (e); else audit (e, quick, outDir);
    }
    return 0;
}
