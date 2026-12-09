// ============================================================================
//  Auditoria de un plugin: arbol de opciones, reaccion a cada ajuste y pruebas
//  de estres. Se compila una vez por plugin (como PluginChecks).
//   1) Arbol: todos los parametros con su rango, opciones y valor por defecto.
//   2) Reaccion: cada parametro en 5 valores (o cada opcion), desde "en blanco"
//      y desde varios presets: cambio de nivel, pico y validez de la salida.
//   3) Automatizacion: cada mando barrido de un extremo a otro en 1 s sobre un
//      seno; se buscan clics (saltos que no estan en la version estatica).
//   4) Silencio tras senal fuerte: coste de CPU (denormales) y colas que no
//      se apagan.
//   5) Frecuencias de muestreo (44,1 / 96 / 192 kHz), bloques raros (1, 17,
//      4096), mono, y señal a 0 dBFS / +6 dBFS.
//   6) CPU: tiempo real consumido con el preset mas caro.
//  Uso: <Plugin>Audit <carpeta_salida>
// ============================================================================
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <chrono>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static juce::String U (const char* t) { return juce::String::fromUTF8 (t); }
static int problems = 0;
static juce::String report;
static void line (const juce::String& s) { report << s << "\n"; }
static void problem (const juce::String& s) { ++problems; report << "- **PROBLEMA:** " << s << "\n"; std::printf ("PROBLEMA: %s\n", s.toRawUTF8()); }

using Buf = juce::AudioBuffer<float>;

// --- Senales ------------------------------------------------------------------
static Buf music (double fs, double secs, float gain = 1.0f, int seed = 1)
{
    const int n = (int) (fs * secs);
    Buf b (2, n); juce::Random rng (seed);
    double ph = 0, phb = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = std::fmod (i / fs, 0.5);
        const double kf = 50 + 110 * std::exp (-t / 0.012);
        ph += juce::MathConstants<double>::twoPi * kf / fs;
        phb += juce::MathConstants<double>::twoPi * 110.0 / fs;
        const double kick = 0.55 * std::exp (-t / 0.12) * std::sin (ph);
        const double bass = 0.18 * std::sin (phb) + 0.06 * std::sin (3 * phb);
        const double mid = 0.10 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / fs) * (0.6 + 0.4 * std::sin (i * 1.3e-4));
        const double th = std::fmod (i / fs, 0.125);
        const double hat = 0.08 * (rng.nextFloat() * 2 - 1) * std::exp (-th / 0.02);
        const double s = rng.nextFloat() < 0.5 ? 0.0 : 0.0;
        juce::ignoreUnused (s);
        b.setSample (0, i, gain * (float) (kick + bass + mid + hat));
        b.setSample (1, i, gain * (float) (kick + bass + 0.8 * mid - hat * 0.7));
    }
    return b;
}
static Buf sine (double fs, double secs, double f, float a)
{
    const int n = (int) (fs * secs); Buf b (2, n);
    for (int i = 0; i < n; ++i) { const float v = a * (float) std::sin (juce::MathConstants<double>::twoPi * f * i / fs); b.setSample (0, i, v); b.setSample (1, i, v); }
    return b;
}

static void process (juce::AudioProcessor& p, Buf& b, int bs)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < b.getNumSamples(); pos += bs)
    {
        const int n = std::min (bs, b.getNumSamples() - pos);
        Buf sub (b.getArrayOfWritePointers(), b.getNumChannels(), pos, n);
        p.processBlock (sub, m);
    }
}

struct Stats { double rmsDb = -200, peak = 0, dc = 0; bool finite = true; };
static Stats stats (const Buf& b, int from = 0)
{
    Stats s; double e = 0, d = 0; long n = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = from; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v)) { s.finite = false; continue; }
            e += (double) v * v; d += v; ++n; s.peak = std::max (s.peak, (double) std::abs (v));
        }
    s.rmsDb = 10 * std::log10 (e / std::max (1L, n) + 1e-30); s.dc = d / std::max (1L, n);
    return s;
}

static std::unique_ptr<juce::AudioProcessor> fresh (double fs, int bs, int ch = 2)
{
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (ch, ch, fs, bs);
    p->prepareToPlay (fs, bs);
    return p;
}

static void setNorm (juce::AudioProcessorParameter* q, float v) { q->beginChangeGesture(); q->setValueNotifyingHost (v); q->endChangeGesture(); }

static juce::String valueText (juce::AudioProcessorParameter* q, float norm) { return q->getText (norm, 64) + (q->getLabel().isNotEmpty() && ! q->getText (norm, 64).contains (q->getLabel()) ? " " + q->getLabel() : juce::String()); }

static bool isInternal (const juce::String& id) { return id == "bypass" || id == "autogain" || id == "delta"; }

static juce::String pid (juce::AudioProcessorParameter* q)
{
    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) return w->paramID;
    return q->getName (64);
}

// Valores a probar de un parametro (normalizados)
static std::vector<float> testValues (juce::AudioProcessorParameter* q)
{
    std::vector<float> v;
    const int steps = q->getNumSteps();
    if (q->isBoolean()) return { 0.0f, 1.0f };
    if (steps > 1 && steps <= 24) { for (int i = 0; i < steps; ++i) v.push_back ((float) i / (float) (steps - 1)); return v; }
    return { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0; const int bs = 512;
    juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/audit"));
    outDir.createDirectory();

    auto base = fresh (fs, bs);
    const juce::String name = base->getName();
    juce::MemoryBlock blank; base->getStateInformation (blank);
    auto params = base->getParameters();
    std::printf ("== %s: %d parametros, %d presets\n", name.toRawUTF8(), params.size(), base->getNumPrograms());

    line ("# " + name);
    line ("");
    line (U ("## Árbol de opciones (") + juce::String (params.size()) + U (" parámetros, ") + juce::String (base->getNumPrograms()) + " presets)");
    line ("");
    line ("| Id | Nombre | Rango / opciones | Por defecto |");
    line ("|---|---|---|---|");
    for (auto* q : params)
    {
        juce::String range;
        if (q->isBoolean()) range = U ("sí / no");
        else if (q->getNumSteps() > 1 && q->getNumSteps() <= 24)
        {
            juce::StringArray opts; for (int i = 0; i < q->getNumSteps(); ++i) opts.add (q->getText ((float) i / (q->getNumSteps() - 1), 40));
            range = opts.joinIntoString (U (" · "));
        }
        else range = valueText (q, 0.0f) + U (" … ") + valueText (q, 1.0f);
        line ("| " + pid (q) + " | " + q->getName (60) + " | " + range + " | " + valueText (q, q->getDefaultValue()) + " |");
    }
    line ("");

    // ---------------- 2) Reaccion -------------------------------------------
    const Buf sig = music (fs, 2.0);
    // presets de partida: en blanco + 3 repartidos
    std::vector<int> starts { -1 };
    const int np = base->getNumPrograms();
    if (np > 2) { starts.push_back (1); starts.push_back (np / 2); starts.push_back (np - 1); }

    auto runFrom = [&] (int start, juce::AudioProcessorParameter* target, float value, Stats& st) -> juce::AudioProcessor*
    {
        static std::unique_ptr<juce::AudioProcessor> p;
        p = fresh (fs, bs);
        p->setStateInformation (blank.getData(), (int) blank.getSize());
        if (start >= 0) p->setCurrentProgram (start);
        if (target != nullptr)
            for (auto* q : p->getParameters()) if (pid (q) == pid (target)) setNorm (q, value);
        p->prepareToPlay (fs, bs);
        Buf b (sig); process (*p, b, bs);
        st = stats (b, (int) (0.5 * fs));
        return p.get();
    };

    Stats ref; runFrom (-1, nullptr, 0, ref);
    const double inDb = stats (sig, (int) (0.5 * fs)).rmsDb;
    line (U ("## Reacción a cada ajuste"));
    line ("");
    line (U ("Señal de prueba: batería, bajo y voz sintéticos (") + juce::String (inDb, 1) + " dBFS RMS). Cambio de nivel respecto a la entrada, en dB, partiendo de *en blanco* y de tres presets.");
    line ("");
    line (U ("| Parámetro | Valores probados → cambio de nivel (dB) | ¿Reacciona? |"));
    line ("|---|---|---|");
    int dead = 0;
    for (auto* q : params)
    {
        if (isInternal (pid (q))) continue;
        juce::StringArray cells; double spread = 0;
        for (int s : starts)
        {
            double lo = 1e9, hi = -1e9; juce::StringArray vals;
            for (float v : testValues (q))
            {
                Stats st; runFrom (s, q, v, st);
                if (! st.finite) problem (pid (q) + " = " + valueText (q, v) + (s >= 0 ? " (preset " + juce::String (s) + ")" : "") + ": salida con NaN/inf");
                if (st.peak > 16.0) problem (pid (q) + " = " + valueText (q, v) + ": pico de " + juce::String (20 * std::log10 (st.peak), 1) + " dBFS (desbordado)");
                if (std::abs (st.dc) > 0.02) problem (pid (q) + " = " + valueText (q, v) + ": continua (DC) de " + juce::String (st.dc, 3));
                const double d = st.rmsDb - inDb;
                lo = std::min (lo, d); hi = std::max (hi, d);
                if (s == -1) vals.add (valueText (q, v) + ": " + juce::String (d, 1));
            }
            spread = std::max (spread, hi - lo);
            if (s == -1) cells = vals;
        }
        const bool reacts = spread > 0.05;
        if (! reacts) ++dead;
        line ("| " + q->getName (40) + " | " + cells.joinIntoString (U (" · ")) + " | " + (reacts ? juce::String (U ("sí (") + juce::String (spread, 1) + " dB)") : juce::String ("no se nota en nivel")) + " |");
    }
    line ("");
    line (juce::String (dead) + U (" parámetros no cambian el nivel con esta señal (normal en frecuencias, formas o mandos que actúan sobre el color, el tiempo o la imagen)."));
    line ("");

    // ---------------- 3) Automatizacion (clics) ------------------------------
    line (U ("## Automatización: barridos de cada mando (búsqueda de clics)"));
    line ("");
    juce::StringArray clicky;
    for (auto* q : params)
    {
        if (isInternal (pid (q)) || q->isBoolean()) continue;
        for (int s : { -1, np > 2 ? np / 2 : -1 })
        {
            auto run = [&] (bool sweep)
            {
                auto p = fresh (fs, 64);
                p->setStateInformation (blank.getData(), (int) blank.getSize());
                if (s >= 0) p->setCurrentProgram (s);
                juce::AudioProcessorParameter* tq = nullptr;
                for (auto* x : p->getParameters()) if (pid (x) == pid (q)) tq = x;
                p->prepareToPlay (fs, 64);
                Buf b = sine (fs, 1.5, 220.0, 0.25f);
                juce::MidiBuffer m;
                for (int pos = 0; pos < b.getNumSamples(); pos += 64)
                {
                    if (sweep && tq) { const float t = juce::jlimit (0.0f, 1.0f, (float) (pos - fs * 0.25) / (float) fs); tq->setValueNotifyingHost (t); }
                    else if (tq && pos == 0) tq->setValueNotifyingHost (0.0f);
                    Buf sub (b.getArrayOfWritePointers(), 2, pos, std::min (64, b.getNumSamples() - pos));
                    p->processBlock (sub, m);
                }
                // segunda diferencia maxima (aspereza instantanea)
                double mx = 0;
                for (int i = (int) (0.2 * fs); i < b.getNumSamples(); ++i)
                    for (int c = 0; c < 2; ++c)
                    {
                        const double d2 = b.getSample (c, i) - 2.0 * b.getSample (c, i - 1) + b.getSample (c, i - 2);
                        if (std::isfinite (d2)) mx = std::max (mx, std::abs (d2));
                    }
                return std::make_pair (mx, stats (b).peak);
            };
            const auto st = run (false), sw = run (true);
            // un seno de 220 Hz a 0,25 tiene d2 ~ 0,25*(2 pi 220/48000)^2 = 2e-4; con el
            // procesado puede crecer, pero un clic real da saltos mucho mayores
            const double limit = std::max (0.02, 8.0 * st.first) + 0.1 * sw.second * 0.0;
            if (sw.first > limit && sw.first > 0.03)
            {
                clicky.add (q->getName (40) + (s >= 0 ? " (desde preset)" : "") + ": " + juce::String (sw.first, 3) + " frente a " + juce::String (st.first, 4));
                break;
            }
        }
    }
    if (clicky.isEmpty()) line (U ("Ningún mando produce saltos al moverse de un extremo a otro."));
    else { line ("Mandos que producen saltos bruscos al automatizarlos (revisar suavizado):"); line (""); for (auto& c : clicky) line ("- " + c); }
    line ("");

    // ---------------- 4) Silencio tras senal fuerte ---------------------------
    line (U ("## Silencio después de señal fuerte (colas y coste en silencio)"));
    line ("");
    {
        double worstTail = -200, worstRatio = 0; juce::String worstName;
        for (int pr = 0; pr < np; ++pr)
        {
            auto p = fresh (fs, bs); p->setCurrentProgram (pr); p->prepareToPlay (fs, bs);
            Buf loud = music (fs, 1.0, 1.4f);
            auto t0 = std::chrono::steady_clock::now(); process (*p, loud, bs); auto t1 = std::chrono::steady_clock::now();
            Buf quiet (2, (int) (fs * 12)); quiet.clear();
            auto t2 = std::chrono::steady_clock::now(); process (*p, quiet, bs); auto t3 = std::chrono::steady_clock::now();
            const double perSecLoud = std::chrono::duration<double> (t1 - t0).count();
            const double perSecQuiet = std::chrono::duration<double> (t3 - t2).count() / 12.0;
            const double ratio = perSecQuiet / std::max (1e-9, perSecLoud);
            const Stats tail = stats (quiet, (int) (fs * 11));
            const double tailLimit = p->getTailLengthSeconds() > 11 ? 0 : -120;
            if (tailLimit < 0 && tail.rmsDb > tailLimit) problem ("preset " + p->getProgramName (pr) + ": tras 11 s de silencio sigue sonando a " + juce::String (tail.rmsDb, 1) + " dBFS");
            if (tail.rmsDb > worstTail) worstTail = tail.rmsDb;
            if (ratio > worstRatio) { worstRatio = ratio; worstName = p->getProgramName (pr); }
        }
        line (U ("Nivel residual máximo tras 11 s de silencio: ") + juce::String (worstTail, 1) + " dBFS.");
        line (U ("Coste en silencio respecto a con señal (peor preset, ") + worstName + "): " + juce::String (worstRatio * 100, 0) + " %" + (worstRatio > 3 ? U (" — **posibles denormales**") : "") + ".");
        if (worstRatio > 3) problem ("en silencio cuesta " + juce::String (worstRatio, 1) + U (" veces más que con señal (") + worstName + ")");
    }
    line ("");

    // ---------------- 5) Robustez ------------------------------------------------
    line ("## Robustez");
    line ("");
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        int bad = 0;
        for (int pr = 0; pr < np; ++pr)
        {
            auto p = fresh (rate, bs); p->setCurrentProgram (pr); p->prepareToPlay (rate, bs);
            Buf b = music (rate, 1.0); process (*p, b, bs);
            const Stats st = stats (b);
            if (! st.finite || st.peak > 16.0) { ++bad; problem ("a " + juce::String (rate / 1000.0, 1) + " kHz el preset " + p->getProgramName (pr) + U (" da salida no válida")); }
        }
        line ("- " + juce::String (rate / 1000.0, 1) + " kHz: " + (bad == 0 ? juce::String ("todos los presets bien") : juce::String (bad) + " presets con problemas"));
    }
    {
        // bloques: 1, 17 y 4096 frente a 512
        double worst = 0; juce::String wn;
        for (int pr = 0; pr < np; ++pr)
        {
            Buf refB = music (fs, 1.0); { auto p = fresh (fs, 512); p->setCurrentProgram (pr); p->prepareToPlay (fs, 512); process (*p, refB, 512); }
            for (int b2 : { 1, 17, 4096 })
            {
                Buf x = music (fs, 1.0); auto p = fresh (fs, b2); p->setCurrentProgram (pr); p->prepareToPlay (fs, b2); process (*p, x, b2);
                const Stats st = stats (x);
                if (! st.finite) problem ("bloques de " + juce::String (b2) + " muestras: NaN en " + p->getProgramName (pr));
                double d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < x.getNumSamples(); ++i) d = std::max (d, (double) std::abs (x.getSample (c, i) - refB.getSample (c, i)));
                if (d > worst) { worst = d; wn = p->getProgramName (pr) + " con bloques de " + juce::String (b2); }
            }
        }
        line (U ("- Bloques de 1, 17 y 4096 muestras: diferencia máxima con bloques de 512 = ") + juce::String (20 * std::log10 (worst + 1e-12), 1) + " dB" + (worst > 1e-3 ? " (" + wn + ")" : juce::String()));
        if (worst > 0.05) problem (U ("el resultado depende mucho del tamaño de bloque: ") + wn + " (" + juce::String (20 * std::log10 (worst), 1) + " dB)");
    }
    {
        bool monoOk = true;
        auto p = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::mono()); l.outputBuses.add (juce::AudioChannelSet::mono());
        if (p->checkBusesLayoutSupported (l))
        {
            p->setPlayConfigDetails (1, 1, fs, bs); p->prepareToPlay (fs, bs);
            for (int pr = 0; pr < np; ++pr)
            {
                p->setCurrentProgram (pr);
                Buf b2 = music (fs, 0.5); Buf m (1, b2.getNumSamples()); m.copyFrom (0, 0, b2, 0, 0, b2.getNumSamples());
                process (*p, m, bs);
                if (! stats (m).finite) { monoOk = false; problem ("en mono el preset " + p->getProgramName (pr) + " da NaN"); }
            }
            line (juce::String ("- Mono: ") + (monoOk ? "todos los presets bien" : "con problemas"));
        }
        else line (U ("- Mono: no admitido (solo estéreo)"));
    }
    {
        int bad = 0;
        for (int pr = 0; pr < np; ++pr)
            for (float g : { 2.0f, 4.0f })   // ~0 dBFS y +6 dBFS de pico
            {
                auto p = fresh (fs, bs); p->setCurrentProgram (pr); p->prepareToPlay (fs, bs);
                Buf b = music (fs, 1.0, g); process (*p, b, bs);
                const Stats st = stats (b);
                if (! st.finite || st.peak > 32.0) { ++bad; problem (U ("señal muy fuerte (+") + juce::String (20 * std::log10 (g * 0.5), 0) + " dB) con " + p->getProgramName (pr) + U (": salida no válida")); }
            }
        line (U ("- Señal a 0 y +6 dBFS: ") + (bad == 0 ? juce::String ("sin problemas") : juce::String (bad) + " casos con problemas"));
    }
    line ("");

    // ---------------- 6) CPU ---------------------------------------------------
    {
        double worst = 0, sum = 0; juce::String wn;
        for (int pr = 0; pr < np; ++pr)
        {
            auto p = fresh (fs, bs); p->setCurrentProgram (pr); p->prepareToPlay (fs, bs);
            Buf b = music (fs, 4.0);
            auto t0 = std::chrono::steady_clock::now(); process (*p, b, bs); auto t1 = std::chrono::steady_clock::now();
            const double pct = std::chrono::duration<double> (t1 - t0).count() / 4.0 * 100.0;
            sum += pct; if (pct > worst) { worst = pct; wn = p->getProgramName (pr); }
        }
        line (U ("## Consumo de CPU (48 kHz estéreo, un núcleo de esta máquina)"));
        line ("");
        line ("- Media de los presets: " + juce::String (sum / np, 2) + " %");
        line (U ("- Preset más caro: ") + wn + U (" — ") + juce::String (worst, 2) + " %");
        std::printf ("CPU media %.2f %%, max %.2f %% (%s)\n", sum / np, worst, wn.toRawUTF8());
    }
    line ("");
    line ("**Problemas encontrados: " + juce::String (problems) + "**");

    outDir.getChildFile (juce::String (JucePlugin_Name) + ".md").replaceWithText (report);
    std::printf ("%d problemas\n", problems);
    return 0;
}
