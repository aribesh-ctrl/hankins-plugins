// Hankins Studio · parametro float que entiende lo que se escribe en su caja de valor
// (en el plugin o en el host): "6 kHz", "6,5 kHz", "10 µs", "Auto", "Oscuro 30", "Más en graves 40"...
// Sin esto, juce convierte el texto con getFloatValue() y "6 kHz" se queda en 6 Hz.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace hs
{
class SmartFloat : public juce::AudioParameterFloat
{
public:
    using juce::AudioParameterFloat::AudioParameterFloat;

    float getValueForText (const juce::String& text) const override
    {
        const auto want = norm (text);
        if (want.isEmpty()) return base().getDefaultValue();

        // 1) el texto coincide con lo que el propio mando muestra
        constexpr int N = 4000;
        //    (si varios valores se muestran igual, p. ej. "Neutro" de 45 a 55, se toma el centro de ese tramo)
        for (int i = 0; i <= N; ++i)
            if (norm (txt ((float) i / N, 64)) == want)
            {
                int j = i; while (j < N && norm (txt ((float) (j + 1) / N, 64)) == want) ++j;
                return (float) (i + j) * 0.5f / N;
            }

        double num = 0; const bool hasNum = firstNumber (want, num);
        const auto prefix = alphaPrefix (want);

        // 2) palabra + numero ("oscuro30", "masengraves40"): el valor con esa palabra y el numero mas cercano
        if (hasNum && prefix.isNotEmpty())
        {
            float best = -1; double bestD = 1e30;
            for (int i = 0; i <= N; ++i)
            {
                const auto t = norm (txt ((float) i / N, 64));
                double n2 = 0;
                if (alphaPrefix (t) == prefix && firstNumber (t, n2) && std::abs (n2 - num) < bestD) { bestD = std::abs (n2 - num); best = (float) i / N; }
            }
            if (best >= 0) return best;
        }
        // 3) solo palabra: la primera que empiece igual ("auto", "apag")
        if (! hasNum)
        {
            for (int i = 0; i <= N; ++i) if (norm (txt ((float) i / N, 64)).startsWith (want)) return (float) i / N;
            return base().getDefaultValue();
        }
        // 4) numero con unidad
        double mult = 1.0;
        if (want.contains ("khz")) mult = 1000.0;
        else if (want.contains (juce::String (juce::CharPointer_UTF8 ("\xc2\xb5s"))) || want.endsWith ("us")) mult = 0.001;
        const auto& r = getNormalisableRange();
        return r.convertTo0to1 (r.snapToLegalValue ((float) juce::jlimit ((double) r.start, (double) r.end, num * mult)));
    }

private:
    // getText y compania son privados en AudioParameterFloat: se llaman a traves de la clase base (publicos alli)
    const juce::AudioProcessorParameter& base() const { return *this; }
    juce::String txt (float v01, int n) const { return base().getText (v01, n); }
    static juce::String norm (const juce::String& s)
    {
        return s.trim().toLowerCase().replaceCharacter ('.', ',').replaceCharacter ((juce::juce_wchar) 0x2212, '-').removeCharacters (" %");
    }
    static bool firstNumber (const juce::String& s, double& out)
    {
        const auto t = s.replaceCharacter (',', '.');
        for (int i = 0; i < t.length(); ++i)
            if (juce::CharacterFunctions::isDigit (t[i]))
            {
                int st = i; if (st > 0 && (t[st - 1] == '-' || t[st - 1] == '+')) --st;
                int en = i; while (en < t.length() && (juce::CharacterFunctions::isDigit (t[en]) || t[en] == '.')) ++en;
                out = t.substring (st, en).getDoubleValue(); return true;
            }
        return false;
    }
    static juce::String alphaPrefix (const juce::String& s)
    {
        juce::String p;
        for (int i = 0; i < s.length() && ! juce::CharacterFunctions::isDigit (s[i]) && s[i] != '-' && s[i] != '+'; ++i) p << juce::String::charToString (s[i]);
        return p;
    }
};
} // namespace hs
