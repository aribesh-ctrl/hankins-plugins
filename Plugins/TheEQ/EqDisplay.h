#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Theme.h"
#include "RefMatch.h"

// ============================================================================
//  EqDisplay: visor con analizador de espectro, curva de EQ y nodos
//  arrastrables.
//    - Arrastrar un nodo: frecuencia y ganancia (Mayus = ajuste fino)
//    - Rueda del raton sobre un nodo: Q
//    - Doble clic en vacio: crea una banda; doble clic en un nodo: la apaga
//    - Clic derecho en un nodo: menu de tipo, dinamica y canal
//    - Clic derecho mantenido en un nodo: se escucha solo esa banda (como Pro-Q)
// ============================================================================
class EqDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EqDisplay (TheEQAudioProcessor&);
    ~EqDisplay() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    int getSelectedBand() const noexcept { return selected; }
    void setSelectedBand (int b);
    std::function<void (int)> onBandSelected;
   #if HEQ_TESTS
    // Solo para capturas: simula el raton en (fx, fy) de la pantalla y, si grab, la pulsacion mantenida
    void captureMouse (float fx, float fy, bool grab)
    {
        const auto r = plotArea();
        mousePos = { r.getX() + fx * r.getWidth(), r.getY() + fy * r.getHeight() };
        if (grab) { frozen = specPost; grabPeaks = findPeaks (frozen, 6); grabbing = true; }
        repaint();
    }
   #endif

private:
    void timerCallback() override;
    void pullAnalyzer (AnalyzerFifo&, std::vector<float>& history, int& writePos, std::vector<float>& spectrumDb);

    // Conversiones de coordenadas
    juce::Rectangle<float> plotArea() const;
    float freqToX (double f) const;
    double xToFreq (float x) const;
    float dbToY (double db) const;          // escala de la EQ (+-24 dB)
    double yToDb (float y) const;
    float specDbToY (double db) const;      // escala del analizador

    juce::Point<float> nodePosition (int band) const;
    int hitTestNode (juce::Point<float>) const;

    juce::RangedAudioParameter* param (int band, const char* name) const;
    void setParam (int band, const char* name, float value);

    TheEQAudioProcessor& proc;

    // EQ por referencia
    void loadReference();
    void applyProposal();
    void updateMatch();
    juce::TextButton refButton { "REFERENCIA" }, applyButton { "APLICAR" };
    juce::ToggleButton listenButton { "ESCUCHAR PISTA" };
    std::unique_ptr<juce::FileChooser> refChooser;
    std::array<double, heq::refmatch::kPoints> refCurve {}, diffCurve {};
    bool hasRef = false, hasDiff = false;
    juce::String refName;
    heq::refmatch::Ltas trackLtas;
    std::vector<float> ltasRing = std::vector<float> ((size_t) heq::refmatch::Ltas::size, 0.0f);
    int ltasPos = 0, ltasSinceFrame = 0;
    std::vector<heq::BandSettings> proposal;

    // Analizador
    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> histPre, histPost, fftData, specPre, specPost, scratch;
    int posPre = 0, posPost = 0;

    int selected = 0, hovered = -1, dragging = -1;

    // Picos del espectro (como el "spectrum grab" de FabFilter): al pasar el raton se marca el pico
    // mas cercano; al mantener pulsado se congela el espectro y se marcan los picos; arrastrando uno
    // se crea una banda en esa frecuencia.
    struct Peak { double hz = 0; float db = 0, dispDb = 0; };
    juce::Point<float> mousePos { -1.0f, -1.0f };
    bool grabbing = false;
    std::vector<float> frozen;
    std::vector<Peak> grabPeaks;
    Peak peakNear (const std::vector<float>& spec, double hz, double octaves) const;
    std::vector<Peak> findPeaks (const std::vector<float>& spec, int maxPeaks) const;
    juce::String peakLabel (const Peak&) const;
    juce::Point<float> dragStartPos;
    double dragStartFreq = 0.0, dragStartGain = 0.0;

    juce::Image planeImage;
    void showBandMenu (int band);
    int rightHeld = -1;
    juce::uint32 rightDownMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqDisplay)
};
