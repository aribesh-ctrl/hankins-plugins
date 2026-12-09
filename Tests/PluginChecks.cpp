// Comprobaciones comunes a todos los plugins de la coleccion:
// arranque en blanco, presets, bypass, delta, auto-ganancia y guardado de estado.
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#if HS_TEST_DRUMS
 #include "DrumSignal.h"
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FALLO: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static const double fs = 48000.0;
static const int bs = 512;

static juce::AudioBuffer<float> testSignal (int n, int seed)
{
    juce::AudioBuffer<float> b (2, n);
    juce::Random rng (seed);
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 70.0 * i / fs)
                      + 0.15f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1200.0 * i / fs)
                      + 0.05f * (rng.nextFloat() * 2 - 1);
       #if HS_TEST_DRUMS
        { const float d = (float) drumsig::sample (i, fs, 1); b.setSample (0, i, d); b.setSample (1, i, 0.9f * d); continue; }   // micro de caja con sangrado
       #endif
       #if HS_TEST_CLIPPED
        const float sc = juce::jlimit (-0.32f, 0.32f, s);   // senal recortada para el declipper
        b.setSample (0, i, sc); b.setSample (1, i, juce::jlimit (-0.32f, 0.32f, 0.8f * s));
        continue;
       #endif
       #if HS_TEST_SIBILANCE
        // "eses" de prueba: rafagas de ruido agudo de 60 ms cada 250 ms
        static float prevN = 0.0f;
        const float nz = rng.nextFloat() * 2 - 1, hf = 0.5f * (nz - prevN); prevN = nz;
        float sAll = s + ((i % (int) (0.25 * fs)) < (int) (0.06 * fs) ? 0.35f * hf : 0.0f);
       #if HS_TEST_MOUTH
        // chasquidos de boca (2 muestras) y golpes de aire (pops) graves
        const int ck = i % (int) (0.3 * fs);
        if (ck == 100) sAll += 0.4f; else if (ck == 101) sAll -= 0.3f;
        const int pp = i % (int) fs;
        if (pp < (int) (0.06 * fs)) { const double t = pp / fs; sAll += (float) (0.9 * std::sin (2 * juce::MathConstants<double>::pi * 45.0 * t) * std::exp (-t / 0.02)); }
       #endif
        b.setSample (0, i, sAll); b.setSample (1, i, 0.8f * sAll);
        continue;
       #endif
        b.setSample (0, i, s);
        b.setSample (1, i, 0.8f * s);
    }
    return b;
}

static juce::AudioBuffer<float> run (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in)
{
    juce::AudioBuffer<float> out (in);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < in.getNumSamples(); pos += bs)
    {
        const int n = std::min (bs, in.getNumSamples() - pos);
        juce::AudioBuffer<float> sub (out.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (sub, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);   // latencia y presets asincronos
    }
    return out;
}

static double maxDiffDelayed (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int latency, int from)
{
    double m = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = from; i < in.getNumSamples(); ++i)
        {
            const float ref = i - latency >= 0 ? in.getSample (c, i - latency) : 0.0f;
            m = std::max (m, (double) std::abs (out.getSample (c, i) - ref));
        }
    return m;
}

static double rmsDb (const juce::AudioBuffer<float>& b, int from)
{
    double e = 0; long n = 0;
    for (int c = 0; c < 2; ++c) for (int i = from; i < b.getNumSamples(); ++i) { e += (double) b.getSample (c, i) * b.getSample (c, i); ++n; }
    return 10 * std::log10 (e / n + 1e-20);
}

static void setParam (juce::AudioProcessor& p, const juce::String& id, float v)
{
    for (auto* x : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (x))
            if (r->paramID == id) r->setValueNotifyingHost (r->convertTo0to1 (v));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (2, 2, fs, bs);
    p->prepareToPlay (fs, bs);
    const auto name = p->getName();
    std::printf ("== %s ==\n", name.toRawUTF8());

    const auto sig = testSignal ((int) fs * 2, 1);

    // 1) En blanco: la salida es identica a la entrada
    {
        auto out = run (*p, sig);
        const double d = maxDiffDelayed (sig, out, p->getLatencySamples(), 4096);
        std::printf ("[1] En blanco: diferencia maxima con la entrada %.2e (latencia %d)\n", d, p->getLatencySamples());
        CHECK (d < 1.0e-4, "el plugin altera el sonido al abrirlo");
    }

    // 2) Todos los presets: nombres, sonido valido
    {
        const int n = p->getNumPrograms();
        std::printf ("[2] %d presets (incluido 'En blanco')\n", n);
        CHECK (n > 5, "pocos presets");
        int changed = 0;
        for (int i = 1; i < n; ++i)
        {
            p->setCurrentProgram (i);
            CHECK (p->getProgramName (i).isNotEmpty(), "preset %d sin nombre", i);
            auto out = run (*p, testSignal ((int) fs, i));
            bool finite = true; float peak = 0;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < out.getNumSamples(); ++k)
            { const float v = out.getSample (c, k); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            CHECK (finite && peak < 8.0f, "preset %d: salida no valida", i);
            const bool ch = maxDiffDelayed (testSignal ((int) fs, i), out, p->getLatencySamples(), 8192) > 1e-3;
            if (ch) ++changed;
            std::printf ("    %2d  %-48s pico %.2f%s\n", i, p->getProgramName (i).toRawUTF8(), peak, ch ? "" : "  (sin cambio)");
        }
       #if HS_IS_METER
        std::printf ("    medidor: %d de %d presets cambian el audio (deben ser 0)\n", changed, n - 1);
        CHECK (changed == 0, "un medidor no debe cambiar el audio");
       #else
        if (changed < n - 1) std::printf ("    aviso: %d preset(s) apenas cambian esta señal de prueba (normal en presets de corrección muy concretos)\n", n - 1 - changed);
       #if HS_PRESETS_NEUTRAL
        std::printf ("    (plugin de mando automatizable: los presets dejan el mando a 0 y no tienen por que cambiar el sonido)\n");
       #else
        CHECK (changed >= (n - 1) * 8 / 10, "demasiados presets no cambian el sonido");
       #endif
       #endif
    }

    // 3) Bypass: con un preset cargado, la salida vuelve a ser la entrada (alineada)
    {
        p->setCurrentProgram (1);
        setParam (*p, "bypass", 1.0f);
        auto out = run (*p, sig);
        const double d = maxDiffDelayed (sig, out, p->getLatencySamples(), 8192);
        std::printf ("[3] Bypass: diferencia con la entrada %.2e\n", d);
        CHECK (d < 1.0e-4, "el bypass no devuelve la senal original");
        setParam (*p, "bypass", 0.0f);
    }

    // 4) Delta en blanco: silencio (los medidores no tienen delta)
   #if ! HS_IS_METER
    {
        p->setCurrentProgram (0);
        setParam (*p, "delta", 1.0f);
        auto out = run (*p, sig);
        float peak = 0;
        for (int c = 0; c < 2; ++c) for (int k = 8192; k < out.getNumSamples(); ++k) peak = std::max (peak, std::abs (out.getSample (c, k)));
        std::printf ("[4] Delta sin procesado: pico %.2e\n", peak);
        CHECK (peak < 1.0e-4, "delta deberia ser silencio sin procesado");
        setParam (*p, "delta", 0.0f);
    }
   #else
    std::printf ("[4] Delta: no aplica en un medidor\n");
   #endif

    // 5) Auto-ganancia: con un preset que cambia el nivel, la salida queda cerca de la entrada
    {
        int best = 1; double bestDiff = 0;
        for (int i = 1; i < p->getNumPrograms(); ++i)
        {
            p->setCurrentProgram (i);
            const double diff = std::abs (rmsDb (run (*p, sig), 24000) - rmsDb (sig, 24000));
            if (diff > bestDiff) { bestDiff = diff; best = i; }
        }
        p->setCurrentProgram (best);
        setParam (*p, "autogain", 1.0f);
        auto out = run (*p, testSignal ((int) fs * 4, 9));
        const double after = std::abs (rmsDb (out, (int) fs * 2) - rmsDb (testSignal ((int) fs * 4, 9), (int) fs * 2));
        std::printf ("[5] Auto-ganancia (preset '%s'): diferencia de nivel %.2f dB -> %.2f dB\n",
                     p->getProgramName (best).toRawUTF8(), bestDiff, after);
        CHECK (after < 1.0, "la auto-ganancia no iguala el nivel");
        setParam (*p, "autogain", 0.0f);
    }

    // 6) Guardar y recuperar el estado (sesion del DAW)
    {
        p->setCurrentProgram (2);
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        int diffs = 0;
        auto pp = p->getParameters(), qp = q->getParameters();
        for (int i = 0; i < pp.size(); ++i)
            if (std::abs (pp[i]->getValue() - qp[i]->getValue()) > 1e-6f) ++diffs;
        std::printf ("[6] Estado guardado y recuperado: %d parametros distintos\n", diffs);
        CHECK (diffs == 0, "el estado no se recupera igual");
    }

    // 7) Fase: en blanco, con la fase invertida sale la entrada cambiada de signo
   #if ! HS_IS_METER
    {
        p->setCurrentProgram (0);
        setParam (*p, "phase", 1.0f);
        auto out = run (*p, sig);
        auto neg = sig; neg.applyGain (-1.0f);
        const double d = maxDiffDelayed (neg, out, p->getLatencySamples(), 8192);
        std::printf ("[7] Fase invertida en blanco: diferencia con la entrada invertida %.2e\n", d);
        CHECK (d < 1.0e-4, "la fase no invierte la senal");
        setParam (*p, "phase", 0.0f);
    }
   #endif

    // 8) Modo de canal: con un preset y "Izquierda", el canal derecho sale intacto;
    //    en blanco y "Mid", la salida es la entrada
   #if ! HS_IS_METER
    {
        p->setCurrentProgram (1);
        setParam (*p, "channel", 3.0f);   // Izquierda
        auto out = run (*p, sig);
        const int lat = p->getLatencySamples();
        double dR = 0;
        for (int k = 8192 + lat; k < out.getNumSamples(); ++k) dR = std::max (dR, (double) std::abs (out.getSample (1, k) - sig.getSample (1, k - lat)));
        p->setCurrentProgram (0);
        setParam (*p, "channel", 1.0f);   // Mid
        auto out2 = run (*p, sig);
        const double dMid = maxDiffDelayed (sig, out2, p->getLatencySamples(), 8192);
        std::printf ("[8] Modo de canal: derecho intacto en 'Izquierda' %.2e, en blanco con 'Mid' %.2e\n", dR, dMid);
        CHECK (dR < 1.0e-4, "en modo Izquierda el canal derecho cambia");
        CHECK (dMid < 1.0e-4, "en blanco con Mid la salida no es la entrada");
        setParam (*p, "channel", 0.0f);
    }
   #endif

    std::printf (failures == 0 ? "TODAS LAS COMPROBACIONES SUPERADAS\n\n" : "%d FALLOS\n\n", failures);
    p->releaseResources();
    return failures == 0 ? 0 : 1;
}
