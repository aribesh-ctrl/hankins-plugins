// Pruebas de los motores de dinamica de Axial Compressor
#include "Dynamics.h"
#include <cstdio>
#include <vector>
#include <functional>
using namespace dyn;
static int fails = 0;
static void check (const char* name, bool ok, double value)
{
    std::printf ("%s %-62s %8.2f\n", ok ? "OK  " : "FALLO", name, value);
    if (! ok) ++fails;
}
constexpr double fs = 48000.0;
// Pasa un seno de amplitud a (dBFS de pico) durante t segundos y devuelve la reduccion al final
static double run (std::function<double (double, double)> eng, double dbfs, double seconds, std::vector<double>* trace = nullptr)
{
    const double a = dbToGain (dbfs);
    double gr = 0;
    for (long i = 0; i < (long) (seconds * fs); ++i)
    {
        const double x = a * std::sin (2 * kPi * 1000.0 * i / fs);
        gr = eng (x, x);
        if (trace && i % 48 == 0) trace->push_back (gr);   // cada ms
    }
    return gr;
}
int main()
{
    // --- Cabina ---
    {
        cabina::Engine e; e.prepare (fs);
        cabina::Params p; p.thr = -20; p.ratio = 4; p.knee = 0; p.attMs = 10; p.relMs = 100;
        auto f = [&] (double l, double r) { return e.process (l, r, p); };
        const double gr = run (f, -10, 1.0);
        check ("Cabina: -10 dBFS, umbral -20, 4:1 -> reduccion ~7,5 dB", std::abs (gr - 7.5) < 1.0, gr);
        std::vector<double> tr;
        run (f, -40, 0.5); run (f, -10, 0.1, &tr);
        check ("Cabina: ataque 10 ms -> a los 10 ms lleva >55 % de la reduccion", tr.size() > 10 && tr[10] > 0.55 * 7.5, tr[10]);
        p.ratio = 20; p.range = 6;
        check ("Cabina: rango limita la reduccion a 6 dB", std::abs (run (f, 0, 0.5) - 6.0) < 0.2, run (f, 0, 0.2));
    }
    // --- Nivelador ---
    {
        nivelador::Engine e; e.prepare (fs);
        nivelador::Params p; p.peak = 60; p.model = nivelador::Gray;
        auto f = [&] (double l, double r) { return e.process (l, r, p); };
        const double gr = run (f, -6, 2.0);
        check ("Nivelador: reduccion de picos 60 con -6 dBFS -> comprime", gr > 3.0, gr);
        std::vector<double> tr; run (f, -80, 1.5, &tr);
        check ("Nivelador: primera etapa del release rapida (a 150 ms < 65 %)", tr[150] < 0.65 * gr, tr[150]);
        check ("Nivelador: segunda etapa lenta (a 500 ms sigue > 15 %)", tr[500] > 0.15 * gr, tr[500]);
        nivelador::Engine e2; e2.prepare (fs); p.model = nivelador::Silver;
        auto f2 = [&] (double l, double r) { return e2.process (l, r, p); };
        run (f2, -6, 2.0); std::vector<double> t2; run (f2, -80, 1.5, &t2);
        check ("Nivelador: Silver suelta antes que Gray", t2[500] < tr[500], t2[500]);
    }
    // --- Sesenta y Siete ---
    {
        fet::Engine e; e.prepare (fs);
        fet::Params p; p.inputDb = 18; p.ratio = 0; p.attack = 4; p.release = 4;
        auto f = [&] (double l, double r) { return e.process (l, r, p); };
        const double gr = run (f, -20, 1.0);
        check ("FET: entrada +18 con -20 dBFS a 4:1 (umbral -10) -> ~6 dB", std::abs (gr - 6.0) < 1.0, gr);
        std::vector<double> slow, fast;
        p.release = 1; run (f, -20, 1.0); run (f, -80, 0.3, &slow);
        fet::Engine e2; e2.prepare (fs); fet::Params q = p; q.release = 7;
        auto g = [&] (double l, double r) { return e2.process (l, r, q); };
        run (g, -20, 1.0); run (g, -80, 0.3, &fast);
        check ("FET: release 7 mas rapido que release 1", fast[100] < slow[100], fast[100]);
        check ("FET: ataque rapidisimo (a 1 ms ya > 50 %)", [&] { fet::Engine e3; e3.prepare (fs); fet::Params r = p; r.attack = 7;
            auto h = [&] (double l, double x) { return e3.process (l, x, r); }; std::vector<double> t; run (h, -80, 0.2); run (h, -20, 0.01, &t); return t[1] > 3.0; }(), 0);
    }
    // --- Mustang ---
    {
        mu::Params p; p.threshold = 5;
        const double r6 = mu::staticGR (-15 + 6, p) / 6.0, r24 = mu::staticGR (-15 + 24, p) / 24.0;
        check ("Mustang: la ratio crece con la reduccion (variable-mu)", r24 > r6, r24 - r6);
        auto releaseAt1s = [&] (int tcIdx)
        {
            mu::Engine e; e.prepare (fs); mu::Params q = p; q.timeConst = tcIdx;
            auto f = [&] (double l, double r) { double a, b; e.process (l, r, q, a, b); return a; };
            const double gr = run (f, -3, 2.0); std::vector<double> t; run (f, -80, 1.2, &t);
            return t[1000] / std::max (gr, 1e-6);
        };
        const double r1 = releaseAt1s (1), r4 = releaseAt1s (4), r7 = releaseAt1s (7);
        check ("Mustang: constante 1 suelta casi todo en 1 s", r1 < 0.2, r1);
        check ("Mustang: constante 4 retiene > 60 % tras 1 s", r4 > 0.6, r4);
        check ("Mustang: constante 7 Hankins entre medias", r7 > r1 && r7 < 1.0, r7);
        // Transitorios: con 20 ms la reduccion tarda mas en entrar
        auto grAt5ms = [&] (double transMs)
        {
            mu::Engine e; e.prepare (fs); mu::Params q = p; q.timeConst = 1; q.transientMs = transMs;
            auto f = [&] (double l, double r) { double a, b; e.process (l, r, q, a, b); return a; };
            run (f, -80, 0.2); std::vector<double> t; run (f, -3, 0.02, &t); return t[5];
        };
        check ("Mustang: control de transitorios deja pasar el golpe", grAt5ms (20) < 0.5 * grAt5ms (0), grAt5ms (20));
    }
    // --- Formacion ---
    {
        bus::Engine e; e.prepare (fs);
        bus::Params p; p.thr = -20; p.ratio = 1; p.attack = 4; p.release = 4;
        auto f = [&] (double l, double r) { return e.process (l, r, p); };
        const double gr = run (f, -8, 1.0);
        check ("Formacion: 4:1, 12 dB por encima -> ~9 dB", std::abs (gr - 9.0) < 1.0, gr);
        bus::Engine e2; e2.prepare (fs); bus::Params q = p;
        auto g = [&] (double l, double r) { return e2.process (l, r, q); };
        run (g, -8, 0.05); std::vector<double> shortHit; run (g, -80, 0.4, &shortHit);
        run (f, -8, 3.0); std::vector<double> longHit; run (f, -80, 0.4, &longHit);
        check ("Formacion: release auto rapido tras un golpe corto", shortHit[200] / 9.0 < longHit[200] / 9.0, shortHit[200]);
    }
    std::printf (fails == 0 ? "TODAS LAS PRUEBAS SUPERADAS\n" : "HAY FALLOS\n");
    return fails == 0 ? 0 : 1;
}
