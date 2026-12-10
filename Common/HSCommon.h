#pragma once
#include "History.h"

// ============================================================================
//  HSCommon.h - Funciones comunes a todos los plugins de Hankins Studio:
//    * parametros comunes: Bypass, Auto-ganancia y Delta
//    * OutputStage: bypass sin clics (alineado con la latencia), auto-ganancia,
//      escucha Delta y medidores de pico de entrada y salida
//    * PresetManager: presets de fabrica (tambien visibles en el menu del DAW)
//      y presets de usuario en ~/Library/Audio/Presets/Hankins Studio/<plugin>
// ============================================================================

#include <juce_audio_processors/juce_audio_processors.h>
#include "SmartParam.h"
#include <vector>
#include <atomic>

namespace hs
{
// replaceState no toca un parametro cuyo valor "desnormalizado" ya coincide: un interruptor que el host
// dejo en 0,26 (que actua como apagado) se quedaria en 0,26 tras cargar un estado con 0. Se deja exacto.
inline void replaceStateExact (juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& tree)
{
    apvts.replaceState (tree);
    for (auto* x : apvts.processor.getParameters())
        if (auto* b = dynamic_cast<juce::AudioParameterBool*> (x))
        {
            const float want = b->get() ? 1.0f : 0.0f;
            if (x->getValue() != want) b->setValueNotifyingHost (want);
        }
}
}

namespace hs
{
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

namespace cid
{
    inline const juce::String bypass   { "bypass" };
    inline const juce::String autoGain { "autogain" };
    inline const juce::String delta    { "delta" };
    inline const juce::String phase    { "phase" };
    inline const juce::String channel  { "channel" };
    inline const juce::String quality  { "quality" };
    inline const juce::String live     { "live" };
}

inline void addCommonParameters (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    using namespace juce;
    l.add (std::make_unique<AudioParameterBool> (ParameterID { cid::bypass, 1 }, "Bypass", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { cid::autoGain, 1 }, T ("Auto-ganancia"), false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { cid::delta, 1 }, "Delta", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { cid::phase, 1 }, T ("Fase invertida"), false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { cid::channel, 1 }, T ("Canal"),
             StringArray { T ("Estéreo"), "Mid", "Side", T ("Izquierda"), "Derecha" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { cid::quality, 1 }, T ("Calidad"), StringArray { "Eco", "Alta" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { cid::live, 1 }, T ("Directo (sin latencia)"), false));
}

// ============================================================================
//  Rampa de ganancia: el host cambia los mandos una vez por bloque; aplicar la
//  ganancia nueva de golpe da un escalon (clic). Aqui se va de la anterior a la
//  nueva muestra a muestra a lo largo del bloque.
// ============================================================================
struct GainRamp
{
    float cur = -1.0f;
    void reset() { cur = -1.0f; }
    // devuelve la ganancia de la muestra i (de n) y avanza al final del bloque con end()
    void apply (float* const* ch, int nCh, int n, float target)
    {
        if (cur < 0.0f) cur = target;
        if (std::abs (target - cur) < 1.0e-6f) { if (cur != 1.0f) for (int c = 0; c < nCh; ++c) juce::FloatVectorOperations::multiply (ch[c], cur, n); cur = target; return; }
        const float step = (target - cur) / (float) juce::jmax (1, n);
        for (int c = 0; c < nCh; ++c) { float g = cur; for (int i = 0; i < n; ++i) { g += step; ch[c][i] *= g; } }
        cur = target;
    }
};

// ============================================================================
class OutputStage
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels)
    {
        fs = sampleRate;
        maxBlock = juce::jmax (32, maxBlockSize);
        nCh = juce::jlimit (1, 2, numChannels);
        dry.setSize (2, maxBlock);
        ring.assign (2, std::vector<float> ((size_t) ringSize, 0.0f));
        writePos = 0;
        msIn = msOut = 0.0;
        agGain = 1.0f;
        bypassMix = -1.0f;
        structInit = false; switchState = 0; switchPos = 0.0f;
    }

    void setLatency (int samples) { latency = juce::jlimit (0, ringSize - 1, samples); }

    // --- Cambios de estructura sin clics ---------------------------------------
    // Los mandos que cambian el camino de la senal (modo, tipo de fase,
    // caracter...) no se aplican de golpe: la salida baja a silencio en 5 ms,
    // se cambia el modo, se espera a que el camino nuevo se llene (su latencia)
    // y vuelve en otros 5 ms. Sin clics ni saltos.
    // El plugin pasa los valores pedidos con requestStructure() antes de
    // process() y lee los que estan en uso con structure(i).
    void requestStructure (std::initializer_list<int> values)
    {
        size_t i = 0;
        for (int v : values) { if (i < requested.size()) requested[i] = v; ++i; }
        if (! structInit) { active = requested; structInit = true; }
    }
    int structure (int i) const { return active[(size_t) juce::jlimit (0, (int) active.size() - 1, i)]; }
    // Sin audio en marcha (al preparar): el camino pedido pasa a ser el activo sin fundido,
    // asi la latencia declarada al host ya es la del modo elegido
    void snapStructure() { active = requested; structInit = true; switchState = 0; switchPos = 0.0f; }

    // inner(buffer) procesa un trozo de como mucho maxBlock muestras
    template <typename Inner>
    void process (juce::AudioBuffer<float>& buffer, int numChannels, bool bypass, bool autoGain, bool delta, Inner&& inner, bool invert = false, int channelMode = 0)
    {
        const int ch = juce::jmin (numChannels, nCh, buffer.getNumChannels());
        // Una muestra NaN o infinita del host envenenaria filtros y envolventes para siempre: se cambia por silencio
        for (int c = 0; c < ch; ++c)
        {
            auto* d = buffer.getWritePointer (c);
            for (int i = 0; i < buffer.getNumSamples(); ++i) if (! std::isfinite (d[i])) d[i] = 0.0f;
        }
        if (bypassMix < 0.0f) bypassMix = bypass ? 1.0f : 0.0f;
        if (phaseGain < -1.5f) phaseGain = invert ? -1.0f : 1.0f;
        requested[5] = ch == 2 ? juce::jlimit (0, 4, channelMode) : 0;   // modo de canal: con el mismo fundido que los modos
        if (! structInit) { active = requested; structInit = true; }

        for (int pos = 0; pos < buffer.getNumSamples(); pos += maxBlock)
        {
            const int n = juce::jmin (maxBlock, buffer.getNumSamples() - pos);
            juce::AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, n);

            // Entrada: pico + copia "seca" retrasada lo mismo que la latencia
            float pIn = 0.0f;
            double eIn = 0.0;
            for (int c = 0; c < ch; ++c)
            {
                auto* x = sub.getReadPointer (c);
                auto* d = dry.getWritePointer (c);
                auto& r = ring[(size_t) c];
                int w = writePos;
                for (int i = 0; i < n; ++i)
                {
                    r[(size_t) w] = x[i];
                    d[i] = r[(size_t) ((w - latency + ringSize) & (ringSize - 1))];
                    w = (w + 1) & (ringSize - 1);
                    pIn = std::max (pIn, std::abs (x[i]));
                    eIn += (double) d[i] * d[i];
                }
            }
            writePos = (writePos + n) & (ringSize - 1);

            // Fundido de cambio de estructura: decidir antes de procesar este trozo
            if (switchState == 0 && requested != active) { switchState = 1; switchPos = 0.0f; }
            if (switchState == 2 && switchHold < 0) switchHold = latency + 64;   // la latencia ya es la del modo nuevo
            const float switchStep = 1.0f / std::max (1.0f, 0.005f * (float) fs);

            // Modo de canal: el plugin procesa solo Mid, Side, izquierda o derecha (en mono duplicado);
            // el resto pasa intacto, con el mismo retraso
            const int cm = ch == 2 ? active[5] : 0;
            if (cm != 0)
            {
                auto* l = sub.getWritePointer (0); auto* r = sub.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const float x = cm == 1 ? 0.5f * (l[i] + r[i]) : cm == 2 ? 0.5f * (l[i] - r[i]) : cm == 3 ? l[i] : r[i];
                    l[i] = r[i] = x;
                }
            }

            inner (sub);

            if (cm != 0)
            {
                auto* l = sub.getWritePointer (0); auto* r = sub.getWritePointer (1);
                const auto* dl = dry.getReadPointer (0); const auto* dr = dry.getReadPointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const float y = 0.5f * (l[i] + r[i]);   // lo procesado (si el efecto abre el estereo, su suma)
                    if (cm == 1)      { const float sd = 0.5f * (dl[i] - dr[i]); l[i] = y + sd; r[i] = y - sd; }
                    else if (cm == 2) { const float md = 0.5f * (dl[i] + dr[i]); l[i] = md + y; r[i] = md - y; }
                    else if (cm == 3) { l[i] = y; r[i] = dr[i]; }
                    else              { l[i] = dl[i]; r[i] = y; }
                }
            }

            double eOut = 0.0;
            for (int c = 0; c < ch; ++c)
            {
                auto* y = sub.getReadPointer (c);
                for (int i = 0; i < n; ++i) eOut += (double) y[i] * y[i];
            }

            // Auto-ganancia: iguala la energia de salida con la de entrada (+-12 dB)
            const double a = 1.0 - std::exp (-(double) n / (0.4 * fs));
            msIn  += a * (eIn / (n * ch) - msIn);
            msOut += a * (eOut / (n * ch) - msOut);
            float target = 1.0f;
            if (autoGain && msIn > 1.0e-7 && msOut > 1.0e-9)
                target = (float) juce::jlimit (0.25, 4.0, std::sqrt (msIn / msOut));
            else if (autoGain)
                target = agGain;   // en silencio se mantiene la ultima ganancia

            const float agStep = (target - agGain) / (float) n;
            const float bTarget = bypass ? 1.0f : 0.0f;
            const float bStep = 1.0f / (0.02f * (float) fs);   // fundido de 20 ms
            const float phTarget = invert ? -1.0f : 1.0f, phStep = 2.0f / (0.01f * (float) fs);   // cambio de fase en 10 ms

            float pOut = 0.0f;
            float g = agGain, b = bypassMix, ph = phaseGain;
            for (int i = 0; i < n; ++i)
            {
                g += agStep;
                ph = phTarget > ph ? std::min (phTarget, ph + phStep) : std::max (phTarget, ph - phStep);
                b = bTarget > b ? std::min (bTarget, b + bStep) : std::max (bTarget, b - bStep);
                // r: 0 = procesado, 1 = original (solo durante un cambio de estructura)
                float r = 0.0f;
                if (switchState == 1) { switchPos = std::min (1.0f, switchPos + switchStep); r = switchPos; }
                else if (switchState == 2)
                {
                    // se espera a que el camino nuevo se llene (su latencia) antes de volver
                    if (switchHold > 0) { --switchHold; r = 1.0f; }
                    else { switchPos = std::max (0.0f, switchPos - switchStep); r = switchPos; }
                }
                for (int c = 0; c < ch; ++c)
                {
                    float* y = sub.getWritePointer (c);
                    const float d = dry.getSample (c, i);
                    float wet = y[i] * g;
                    if (r > 0.0f) wet *= (1.0f - r);   // baja a silencio 5 ms: si cambia la latencia, la senal original tambien salta
                    if (delta) wet -= d;
                    else wet *= ph;   // fase: solo la senal procesada (el bypass y el delta no se invierten)
                    const float out = (1.0f - b) * wet + b * d;
                    y[i] = out;
                    pOut = std::max (pOut, std::abs (out));
                }
            }
            agGain = target;
            bypassMix = b;
            phaseGain = ph;
            if (switchState == 1 && switchPos >= 1.0f) { active = requested; switchState = 2; switchHold = -1; }   // el siguiente trozo ya usa el modo nuevo
            else if (switchState == 2 && switchPos <= 0.0f) switchState = 0;

            peakIn.store (std::max (peakIn.load(), pIn));
            peakOut.store (std::max (peakOut.load(), pOut));
        }
    }

    std::atomic<float> peakIn { 0.0f }, peakOut { 0.0f };   // la interfaz los lee y los pone a cero

private:
    static constexpr int ringSize = 1 << 17;
    double fs = 48000.0, msIn = 0.0, msOut = 0.0;
    int maxBlock = 512, nCh = 2, latency = 0, writePos = 0;
    float agGain = 1.0f, bypassMix = -1.0f, phaseGain = -2.0f;
    juce::AudioBuffer<float> dry;
    std::vector<int> requested = std::vector<int> (6, 0), active = std::vector<int> (6, 0);
    bool structInit = false;
    int switchState = 0, switchHold = 0;
    float switchPos = 0.0f;
    std::vector<std::vector<float>> ring;
};

// ============================================================================
struct Preset
{
    juce::String category;   // "Instrumento/Voz", "Estilo/Pop", "Tarea/Limpiar"...
    juce::String name;
    std::vector<std::pair<juce::String, float>> values;   // id -> valor real (lo no listado vuelve a su valor por defecto)
    juce::String section;    // opcional: modo del plugin (p. ej. "Pulso" dentro de Vuelo EQ)
};

class PresetManager
{
public:
    PresetManager (juce::AudioProcessor& p, std::vector<Preset> factoryPresets, juce::String pluginName)
        : proc (p), factory (std::move (factoryPresets)), plugin (std::move (pluginName)),
          history (p, [] (const juce::String& id) { return isExcluded (id); }) {}

    ParamHistory history;   // deshacer / rehacer y A/B

    // --- Programas visibles en el DAW: 0 = "En blanco", luego los de fabrica --
    int getNumPrograms() const { return (int) factory.size() + 1; }
    juce::String getProgramName (int i) const
    {
        if (i <= 0 || i > (int) factory.size()) return T ("En blanco");
        const auto& f = factory[(size_t) i - 1];
        return (f.section.isNotEmpty() ? f.section + T (" · ") : juce::String()) + f.category.fromLastOccurrenceOf ("/", false, false) + " - " + f.name;
    }
    int getCurrentProgram() const { return currentIndex; }

    void loadProgram (int i)
    {
        if (i <= 0 || i > (int) factory.size()) { apply ({}); currentName = T ("En blanco"); currentIndex = 0; }
        else { apply (factory[(size_t) i - 1].values); currentName = factory[(size_t) i - 1].name; currentIndex = i; }
        if (onLoaded) onLoaded();
        if (onChange) onChange();
    }

    const std::vector<Preset>& getFactory() const { return factory; }
    juce::String getCurrentName() const { return currentName; }
    std::function<void()> onLoaded;   // para que el procesador reinicie su estado (envolventes, rampas) al cargar un preset

    // --- Presets de usuario ---------------------------------------------------
    juce::File userFolder() const
    {
       #if JUCE_MAC
        auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets");
       #else
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #endif
        return base.getChildFile ("Hankins Studio").getChildFile (plugin);
    }

    juce::Array<juce::File> userPresets() const
    {
        auto files = userFolder().findChildFiles (juce::File::findFiles, false, "*.hspreset");
        files.sort();
        return files;
    }

    bool saveUser (const juce::String& name)
    {
        auto folder = userFolder();
        folder.createDirectory();
        juce::XmlElement xml ("HankinsPreset");
        xml.setAttribute ("plugin", plugin);
        xml.setAttribute ("name", name);
        for (auto* p : proc.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (! isExcluded (r->paramID))
                {
                    auto* e = xml.createNewChildElement ("P");
                    e->setAttribute ("id", r->paramID);
                    e->setAttribute ("v", (double) r->convertFrom0to1 (r->getValue()));
                }
        const bool ok = xml.writeTo (folder.getChildFile (juce::File::createLegalFileName (name) + ".hspreset"));
        if (ok) { currentName = name; currentIndex = 0; if (onChange) onChange(); }
        return ok;
    }

    bool loadUser (const juce::File& f)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("HankinsPreset")) return false;
        std::vector<std::pair<juce::String, float>> v;
        for (auto* e : xml->getChildWithTagNameIterator ("P"))
            v.emplace_back (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v"));
        apply (v);
        currentName = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
        currentIndex = 0;
        if (onChange) onChange();
        return true;
    }

    std::function<void()> onChange;

private:
    static bool isExcluded (const juce::String& id) { return id == cid::bypass || id == cid::autoGain || id == cid::delta || id == cid::phase || id == cid::channel || id == cid::quality || id == cid::live; }

    void apply (const std::vector<std::pair<juce::String, float>>& values)
    {
        history.beginBatch();   // cargar un preset = un paso de deshacer
        struct End { ParamHistory& h; ~End() { h.endBatch(); } } end { history };
        for (auto* p : proc.getParameters())
        {
            auto* r = dynamic_cast<juce::RangedAudioParameter*> (p);
            if (r == nullptr || isExcluded (r->paramID)) continue;
            float norm = r->getDefaultValue();
            for (auto& [id, v] : values)
                if (id == r->paramID) { norm = r->convertTo0to1 (v); break; }
            r->beginChangeGesture();
            r->setValueNotifyingHost (norm);
            r->endChangeGesture();
        }
    }

    juce::AudioProcessor& proc;
    std::vector<Preset> factory;
    juce::String plugin;
    juce::String currentName { T ("En blanco") };
    int currentIndex = 0;
};

// Ajustes globales de la coleccion (ayudas, tema...) compartidos por todos los plugins
inline juce::PropertiesFile& globalSettings()
{
    static juce::PropertiesFile file ([]
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Settings";
        o.filenameSuffix = ".settings";
        o.folderName = "Hankins Studio";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }());
    return file;
}

} // namespace hs
