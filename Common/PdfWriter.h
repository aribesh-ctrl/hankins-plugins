#pragma once

// ============================================================================
//  PdfWriter.h - Generador de PDF minimo (sin librerias externas) para los
//  informes de la coleccion: paginas A4, texto Helvetica (con acentos, en
//  WinAnsi), rectangulos, lineas, circulos y una imagen RGB comprimida.
// ============================================================================

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

namespace hs::pdf
{
struct Rgb { float r, g, b; };
inline Rgb rgb (juce::Colour c) { return { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() }; }

class Document
{
public:
    static constexpr float W = 595.0f, H = 842.0f;   // A4 en puntos

    void newPage() { pages.push_back (std::make_unique<juce::MemoryOutputStream>()); }
    float pageHeight() const { return H; }
    int pageCount() const { return (int) pages.size(); }

    // Coordenadas con el origen arriba a la izquierda (mas comodo para maquetar)
    void rect (float x, float y, float w, float h, Rgb c)
    { cur() << col (c, true) << f (x) << ' ' << f (H - y - h) << ' ' << f (w) << ' ' << f (h) << " re f\n"; }
    void line (float x1, float y1, float x2, float y2, Rgb c, float width = 0.6f)
    { cur() << col (c, false) << f (width) << " w " << f (x1) << ' ' << f (H - y1) << " m " << f (x2) << ' ' << f (H - y2) << " l S\n"; }
    void circle (float cx, float cy, float r, Rgb c)
    {
        const float k = 0.5523f * r, y = H - cy;
        cur() << col (c, true) << f (cx + r) << ' ' << f (y) << " m "
              << f (cx + r) << ' ' << f (y + k) << ' ' << f (cx + k) << ' ' << f (y + r) << ' ' << f (cx) << ' ' << f (y + r) << " c "
              << f (cx - k) << ' ' << f (y + r) << ' ' << f (cx - r) << ' ' << f (y + k) << ' ' << f (cx - r) << ' ' << f (y) << " c "
              << f (cx - r) << ' ' << f (y - k) << ' ' << f (cx - k) << ' ' << f (y - r) << ' ' << f (cx) << ' ' << f (y - r) << " c "
              << f (cx + k) << ' ' << f (y - r) << ' ' << f (cx + r) << ' ' << f (y - k) << ' ' << f (cx + r) << ' ' << f (y) << " c f\n";
    }
    // y = linea base. spacing = espaciado entre letras (como en la marca)
    void text (float x, float y, float size, bool bold, Rgb c, const juce::String& s, float spacing = 0.0f)
    {
        cur() << "BT " << col (c, true) << (bold ? "/F2 " : "/F1 ") << f (size) << " Tf " << f (spacing) << " Tc "
              << f (x) << ' ' << f (H - y) << " Td (" << encode (s) << ") Tj ET\n";
    }
    // Ancho aproximado (Helvetica) para alinear a la derecha o centrar
    static float width (const juce::String& s, float size, bool bold, float spacing = 0.0f)
    {
        float w = 0;
        for (auto ch : s)
        {
            const juce::juce_wchar c = ch;
            float k = 0.556f;
            if (c == ' ' ) k = 0.278f;
            else if (c == 'i' || c == 'l' || c == 'j' || c == '.' || c == ',' || c == ':' || c == '\'' || c == '|') k = 0.24f;
            else if (c == 'f' || c == 't' || c == 'r' || c == 'I' || c == '(' || c == ')' || c == '-') k = 0.333f;
            else if (c == 'm' || c == 'M' || c == 'W' || c == 'w') k = 0.833f;
            else if (c >= 'A' && c <= 'Z') k = 0.667f;
            w += k * size * (bold ? 1.04f : 1.0f) + spacing;
        }
        return w;
    }
    void image (const juce::Image& img, float x, float y, float w, float h)
    {
        images.push_back (img.convertedToFormat (juce::Image::RGB));
        cur() << "q " << f (w) << " 0 0 " << f (h) << ' ' << f (x) << ' ' << f (H - y - h) << " cm /Im" << (int) images.size() << " Do Q\n";
        imagePage.push_back ((int) pages.size() - 1);
    }

    juce::MemoryBlock build() const
    {
        juce::MemoryOutputStream out;
        std::vector<juce::int64> offsets;
        auto obj = [&] (const juce::String& body) { offsets.push_back (out.getPosition()); out << (int) offsets.size() << " 0 obj\n" << body << "\nendobj\n"; };
        out << "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
        const int nPages = (int) pages.size(), nImg = (int) images.size();
        // 1 catalogo, 2 paginas, 3-4 fuentes, luego imagenes, luego (pagina, contenido) por pagina
        const int firstImg = 5, firstPage = firstImg + nImg;
        obj ("<< /Type /Catalog /Pages 2 0 R >>");
        juce::String kids; for (int i = 0; i < nPages; ++i) kids << (firstPage + 2 * i) << " 0 R ";
        obj ("<< /Type /Pages /Kids [" + kids + "] /Count " + juce::String (nPages) + " >>");
        obj ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
        obj ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");
        for (int i = 0; i < nImg; ++i)
        {
            const auto& im = images[(size_t) i];
            juce::MemoryBlock raw;
            {
                juce::Image::BitmapData bd (im, juce::Image::BitmapData::readOnly);
                juce::MemoryOutputStream rs (raw, false);
                for (int yy = 0; yy < im.getHeight(); ++yy)
                    for (int xx = 0; xx < im.getWidth(); ++xx) { auto c = bd.getPixelColour (xx, yy); rs.writeByte ((char) c.getRed()); rs.writeByte ((char) c.getGreen()); rs.writeByte ((char) c.getBlue()); }
            }
            juce::MemoryBlock z;
            { juce::MemoryOutputStream zs (z, false); juce::GZIPCompressorOutputStream gz (zs, 9); gz.write (raw.getData(), raw.getSize()); }
            offsets.push_back (out.getPosition());
            out << (int) offsets.size() << " 0 obj\n<< /Type /XObject /Subtype /Image /Width " << im.getWidth() << " /Height " << im.getHeight()
                << " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /Length " << (int) z.getSize() << " >>\nstream\n";
            out.write (z.getData(), z.getSize());
            out << "\nendstream\nendobj\n";
        }
        for (int p = 0; p < nPages; ++p)
        {
            juce::String xobj;
            for (int i = 0; i < nImg; ++i) if (imagePage[(size_t) i] == p) xobj << "/Im" << (i + 1) << ' ' << (firstImg + i) << " 0 R ";
            obj ("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> /XObject << "
                 + xobj + ">> >> /Contents " + juce::String (firstPage + 2 * p + 1) + " 0 R >>");
            const auto& content = *pages[(size_t) p];
            offsets.push_back (out.getPosition());
            out << (int) offsets.size() << " 0 obj\n<< /Length " << (int) content.getDataSize() << " >>\nstream\n";
            out.write (content.getData(), content.getDataSize());
            out << "\nendstream\nendobj\n";
        }
        const auto xref = out.getPosition();
        out << "xref\n0 " << (int) offsets.size() + 1 << "\n0000000000 65535 f \n";
        for (auto o : offsets) out << juce::String (o).paddedLeft ('0', 10) << " 00000 n \n";
        out << "trailer\n<< /Size " << (int) offsets.size() + 1 << " /Root 1 0 R >>\nstartxref\n" << (int) xref << "\n%%EOF\n";
        return out.getMemoryBlock();
    }

private:
    juce::MemoryOutputStream& cur() { if (pages.empty()) newPage(); return *pages.back(); }
    static juce::String f (float v) { return juce::String (v, 2); }
    static juce::String col (Rgb c, bool fillCol) { return juce::String (c.r, 3) + " " + juce::String (c.g, 3) + " " + juce::String (c.b, 3) + (fillCol ? " rg " : " RG "); }

    // Texto en WinAnsi: los acentos del espanol van como codigos octales
    static juce::String encode (const juce::String& s)
    {
        juce::String o;
        for (auto ch : s)
        {
            juce::juce_wchar c = ch;
            int code = (int) c;
            if (c == 0x2264) { o << "<="; continue; }   // ≤ no existe en WinAnsi
            if (c == 0x2265) { o << ">="; continue; }
            if (c == 0x2026) code = 0x85; else if (c == 0x2013) code = 0x96; else if (c == 0x2014) code = 0x97;
            else if (c == 0x2018 || c == 0x2019) code = '\''; else if (c == 0x201C || c == 0x201D) code = '"';
            else if (c == 0x2212) code = '-'; else if (c == 0x2022) code = 0x95;
            else if (c > 0xFF) code = '?';
            if (code == '(' || code == ')' || code == '\\') o << '\\' << juce::String::charToString ((juce::juce_wchar) code);
            else if (code < 32 || code > 126) o << '\\' << juce::String ((code >> 6) & 7) << juce::String ((code >> 3) & 7) << juce::String (code & 7);
            else o << juce::String::charToString ((juce::juce_wchar) code);
        }
        return o;
    }

    std::vector<std::unique_ptr<juce::MemoryOutputStream>> pages;
    std::vector<juce::Image> images;
    std::vector<int> imagePage;
};
} // namespace hs::pdf
