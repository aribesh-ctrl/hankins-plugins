#pragma once
#include <array>

// ============================================================================
//  LinearPhaseEngine
//  Convierte la respuesta en magnitud de las bandas en filtros FIR simetricos
//  (fase lineal) y los aplica con una convolucion por particiones propia
//  (bloques de 256, transformada de 512). Antes se usaba la de JUCE, que carga
//  los filtros en un hilo aparte: al exportar justo despues de abrir la
//  sesion, los primeros milisegundos podian salir sin filtrar. Ahora los
//  filtros se calculan en prepare() y se cambian en el hilo de audio, con un
//  fundido de un bloque y sin perder el historial (el espectro de la entrada
//  se comparte entre el filtro viejo y el nuevo): el resultado es siempre el
//  mismo, render a render.
//
//  Para soportar bandas Mid/Side y L/R a la vez sin sumar latencia, la cadena
//  completa se expresa como una matriz 2x2 de filtros:
//      L' = T00 * L + T01 * R
//      R' = T10 * L + T11 * R
//  donde T00 = HL (HM + HS) / 2, T01 = HR (HM - HS) / 2, etc.
//  Todas las respuestas son reales (fase cero), asi que los cuatro FIR son
//  simetricos y la latencia es siempre la mitad del tamano del kernel.
//
//  rebuild() se llama desde el hilo de mensajes; process() desde el de audio.
// ============================================================================

#include <juce_dsp/juce_dsp.h>
#include <complex>
#include "FilterDesign.h"

namespace heq
{
class LinearPhaseEngine
{
public:
    struct BandSnapshot
    {
        bool active = false;
        BandSettings settings;
        Placement placement = Placement::Stereo;
    };

    LinearPhaseEngine();

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    // Tamano del kernel para un indice de resolucion (0..3) y la frecuencia actual
    static int kernelSizeFor (int resolutionIndex, double sampleRate);

    // Hilo de mensajes (o de fondo): calcula y envia los nuevos kernels
    void rebuild (const std::array<BandSnapshot, kNumBands>& bands, int resolutionIndex);

    // Hilo de audio
    void process (juce::dsp::AudioBlock<float>& block);

    int getLatencySamples() const noexcept { return latency.load(); }

    ~LinearPhaseEngine();

    void freeRetired();   // desde el hilo de mensajes (temporizador)
private:
    static constexpr int B = 256, N = 2 * B, Bins = B + 1;
    using Cpx = std::complex<float>;

    // Juego de filtros ya transformados: H[k][p][bin]
    struct Kernels
    {
        int K = 0, P = 0;
        bool cross = false;
        std::array<std::vector<Cpx>, 4> H;   // P * Bins cada uno
    };

    std::unique_ptr<Kernels> makeKernels (const std::array<std::vector<double>, 4>& resp, int K, bool cross);
    void computeBlock();

    std::atomic<Kernels*> pending { nullptr };
    // filtros ya usados: el hilo de audio los deja aqui y el temporizador del editor/proceso los borra (nunca se libera memoria en el hilo de audio)
    static constexpr int graveSlots = 32;
    std::array<std::atomic<Kernels*>, graveSlots> retired {};
    void retire (Kernels* k) noexcept;
    Kernels* current = nullptr;
    Kernels* fadingOut = nullptr;   // filtro anterior durante el fundido de un bloque

    juce::dsp::FFT fftN { 9 };   // 512
    int maxP = 0, fdlPos = 0, fifoPos = 0;
    std::array<std::vector<Cpx>, 2> fdl;           // espectros de los ultimos bloques de entrada
    std::array<std::vector<float>, 2> inPrev, inCur, outBuf;
    std::vector<float> work;
    std::vector<Cpx> acc, acc2;

    double sampleRate = 44100.0;
    int numChannels = 2;
    std::atomic<int> latency { 0 };
    bool crossWasActive = false;
    int crossHoldTicks = 0;

    std::unique_ptr<juce::dsp::FFT> fft;
    int fftOrder = 0;
    std::vector<float> fftBuffer;
};

} // namespace heq
