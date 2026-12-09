#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "FilterDesign.h"

namespace heq
{
// Texto con tildes (los ficheros estan en UTF-8)
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

enum class PhaseMode { ZeroLatency = 0, Linear, Mixed };
enum class Character { Clean = 0, Subtle, Warm, Tape };

namespace ids
{
    inline juce::String band (int b, const char* name) { return "b" + juce::String (b + 1) + "_" + name; }

    // Por banda
    constexpr const char* on        = "on";
    constexpr const char* type      = "type";
    constexpr const char* freq      = "freq";
    constexpr const char* gain      = "gain";
    constexpr const char* q         = "q";
    constexpr const char* slope     = "slope";
    constexpr const char* placement = "place";
    constexpr const char* dynOn     = "dyn";
    constexpr const char* threshold = "thr";
    constexpr const char* range     = "range";
    constexpr const char* ratio     = "ratio";
    constexpr const char* attack    = "att";
    constexpr const char* release   = "rel";

    // Globales
    inline const juce::String phaseMode   { "phase_mode" };
    inline const juce::String resolution  { "lin_res" };
    inline const juce::String crossover   { "mix_xover" };
    inline const juce::String character   { "character" };
    inline const juce::String analogQ     { "analog_q" };
    inline const juce::String outputGain  { "out_gain" };
    inline const juce::String eqMode      { "eq_mode" };
}

juce::StringArray bandTypeNames();
juce::StringArray slopeNames();
juce::StringArray placementNames();
juce::StringArray phaseModeNames();
juce::StringArray resolutionNames();
juce::StringArray characterNames();
juce::StringArray eqModeNames();   // Vuelo, Pulso, Lancaster

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Valores por defecto de cada banda (frecuencias repartidas por el espectro)
float defaultBandFreq (int band);

// Punteros rapidos a los parametros de una banda (lectura sin bloqueos)
struct BandParamPointers
{
    std::atomic<float>* on = nullptr;
    std::atomic<float>* type = nullptr;
    std::atomic<float>* freq = nullptr;
    std::atomic<float>* gain = nullptr;
    std::atomic<float>* q = nullptr;
    std::atomic<float>* slope = nullptr;
    std::atomic<float>* placement = nullptr;
    std::atomic<float>* dynOn = nullptr;
    std::atomic<float>* threshold = nullptr;
    std::atomic<float>* range = nullptr;
    std::atomic<float>* ratio = nullptr;
    std::atomic<float>* attack = nullptr;
    std::atomic<float>* release = nullptr;

    void attach (juce::AudioProcessorValueTreeState& s, int band);
};

} // namespace heq
