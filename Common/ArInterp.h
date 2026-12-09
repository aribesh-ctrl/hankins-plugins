// ============================================================================
//  Interpolacion autorregresiva (Janssen / Veldhuis, "LSAR"):
//  rellena un hueco de muestras perdidas de forma que el error de prediccion
//  de un modelo AR (estimado con el audio de alrededor) sea minimo. Es el
//  metodo clasico de los declickers y declippers; reconstruye bien tramos de
//  hasta unos milisegundos.
//  Coste: la matriz es de banda (ancho = orden), asi que se resuelve con un
//  Cholesky de banda: O(hueco * orden^2).
// ============================================================================
#pragma once
#include <vector>
#include <cmath>
#include <functional>
#include <algorithm>

namespace arint
{
// Levinson-Durbin: a[0] = 1, a[1..p]
inline bool levinson (const std::vector<double>& r, int p, std::vector<double>& a)
{
    a.assign ((size_t) p + 1, 0.0); a[0] = 1.0;
    double err = r[0];
    if (err <= 1e-18) return false;
    std::vector<double> tmp ((size_t) p + 1);
    for (int i = 1; i <= p; ++i)
    {
        double acc = r[(size_t) i];
        for (int j = 1; j < i; ++j) acc += a[(size_t) j] * r[(size_t) (i - j)];
        const double k = -acc / err;
        tmp = a;
        for (int j = 1; j < i; ++j) a[(size_t) j] = tmp[(size_t) j] + k * tmp[(size_t) (i - j)];
        a[(size_t) i] = k;
        err *= (1 - k * k);
        if (err <= 1e-18) return false;
    }
    return true;
}

// get(i) / set(i, v) acceden a la muestra de indice absoluto i.
// Se rellenan [s, e] (inclusive). ctx muestras sanas a cada lado para el modelo.
inline bool fill (long s, long e, int order, int ctx,
                  const std::function<double (long)>& get, const std::function<void (long, double)>& set)
{
    const int len = (int) (e - s + 1), p = order;
    if (len <= 0 || ctx < 2 * p) return false;

    // Modelo AR con el audio de antes y de despues (autocorrelacion con ventana)
    std::vector<double> r ((size_t) p + 1, 0.0);
    auto addSeg = [&] (long a, long b)
    {
        std::vector<double> x ((size_t) (b - a));
        for (long i = a; i < b; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * (i - a + 0.5) / (double) (b - a));
            x[(size_t) (i - a)] = get (i) * w;
        }
        for (int k = 0; k <= p; ++k)
            for (size_t i = (size_t) k; i < x.size(); ++i) r[(size_t) k] += x[i] * x[i - (size_t) k];
    };
    addSeg (s - ctx, s);
    addSeg (e + 1, e + 1 + ctx);
    r[0] *= 1.0 + 1e-6;   // un pelin de regularizacion
    std::vector<double> a;
    if (! levinson (r, p, a)) return false;

    // Ecuaciones normales: M x_u = -b, con M de banda (ancho p)
    const int bw = p;
    std::vector<double> M ((size_t) len * (size_t) (bw + 1), 0.0);   // M[i][i+d], d = 0..bw
    std::vector<double> rhs ((size_t) len, 0.0);
    auto Mref = [&] (int i, int d) -> double& { return M[(size_t) i * (size_t) (bw + 1) + (size_t) d]; };
    for (long n = s; n <= e + p; ++n)
    {
        // e[n] = sum_k a_k x[n-k]
        double known = 0;
        int u0 = -1, u1 = -1;
        for (int k = 0; k <= p; ++k)
        {
            const long idx = n - k;
            if (idx >= s && idx <= e) { const int u = (int) (idx - s); if (u1 < 0) u1 = u; u0 = u; }
            else known += a[(size_t) k] * get (idx);
        }
        if (u1 < 0) continue;
        for (int ui = u0; ui <= u1; ++ui)
        {
            const double ci = a[(size_t) (n - (s + ui))];
            rhs[(size_t) ui] -= ci * known;
            for (int uj = ui; uj <= u1; ++uj)
                Mref (ui, uj - ui) += ci * a[(size_t) (n - (s + uj))];
        }
    }
    // Cholesky de banda (en sitio): M = L L^T, se guarda L^T en M
    for (int i = 0; i < len; ++i)
    {
        for (int k = std::max (0, i - bw); k < i; ++k)
        {
            const double lki = Mref (k, i - k);
            for (int j = i; j <= std::min (len - 1, k + bw); ++j) Mref (i, j - i) -= lki * Mref (k, j - k);
        }
        const double d = Mref (i, 0);
        if (d <= 1e-14) return false;
        const double sd = std::sqrt (d);
        for (int j = i; j <= std::min (len - 1, i + bw); ++j) Mref (i, j - i) /= sd;
    }
    // L y = rhs ; L^T x = y
    std::vector<double> y ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        double acc = rhs[(size_t) i];
        for (int k = std::max (0, i - bw); k < i; ++k) acc -= Mref (k, i - k) * y[(size_t) k];
        y[(size_t) i] = acc / Mref (i, 0);
    }
    for (int i = len - 1; i >= 0; --i)
    {
        double acc = y[(size_t) i];
        for (int j = i + 1; j <= std::min (len - 1, i + bw); ++j) acc -= Mref (i, j - i) * y[(size_t) j];
        y[(size_t) i] = acc / Mref (i, 0);
    }
    for (int i = 0; i < len; ++i)
    {
        if (! std::isfinite (y[(size_t) i])) return false;
    }
    for (int i = 0; i < len; ++i) set (s + i, y[(size_t) i]);
    return true;
}
} // namespace arint
