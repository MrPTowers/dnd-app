#include "core/pdf.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

// stb's zlib compressor for pictures (static: the app has its own copy of stb_image_write).
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace dnd {

namespace {
// Helvetica's character widths (per 1000 units) for ASCII 32-126, from the standard font metrics.
constexpr int kHelvetica[95] = {278,  278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
                                556,  556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
                                1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
                                667,  778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
                                333,  556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
                                556,  556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584};

std::string number(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", v);
    return buf;
}

std::string escapePdf(const std::string& s) {
    std::string out;
    for (char ch : s) {
        if (ch == '(' || ch == ')' || ch == '\\') out += '\\';
        out += ch;
    }
    return out;
}
} // namespace

std::string toWinAnsi(const std::string& utf8) {
    std::string out;
    for (std::size_t i = 0; i < utf8.size();) {
        const auto b = static_cast<unsigned char>(utf8[i]);
        unsigned cp = 0;
        int len = 1;
        if (b < 0x80) {
            cp = b;
        } else if ((b >> 5) == 6 && i + 1 < utf8.size()) {
            cp = ((b & 0x1Fu) << 6) | (static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu);
            len = 2;
        } else if ((b >> 4) == 14 && i + 2 < utf8.size()) {
            cp = ((b & 0x0Fu) << 12) | ((static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3Fu);
            len = 3;
        } else {
            cp = '?';
            len = (b >> 3) == 30 ? 4 : 1;
        }
        i += static_cast<std::size_t>(len);
        if (cp == '\n' || cp == '\t') cp = ' ';
        if (cp < 0x20) continue;
        switch (cp) {
        case 0x2018: out += '\x91'; break;
        case 0x2019: out += '\x92'; break;
        case 0x201C: out += '\x93'; break;
        case 0x201D: out += '\x94'; break;
        case 0x2022: out += '\x95'; break;
        case 0x2013: out += '\x96'; break;
        case 0x2014: out += '\x97'; break;
        case 0x2026: out += '\x85'; break;
        case 0x2212: out += '-'; break; // minus sign
        case 0x2192: out += "->"; break;
        case 0x2605:
        case 0x2726: out += '*'; break; // stars
        default: out += cp < 0x100 ? static_cast<char>(cp) : '?';
        }
    }
    return out;
}

double PdfDocument::textWidth(const std::string& utf8, double size, bool bold) {
    double units = 0;
    for (char ch : toWinAnsi(utf8)) {
        const auto c = static_cast<unsigned char>(ch);
        units += c >= 32 && c <= 126 ? kHelvetica[c - 32] : 556;
    }
    // Bold is a little wider; the regular widths plus 6% keep wrapped bold text inside its box.
    return units * size / 1000.0 * (bold ? 1.06 : 1.0);
}

std::vector<std::string> PdfDocument::wrap(const std::string& utf8, double size, double width, bool bold) {
    std::vector<std::string> lines;
    std::istringstream paragraphs(utf8);
    std::string paragraph;
    while (std::getline(paragraphs, paragraph)) {
        std::istringstream words(paragraph);
        std::string word, current;
        while (words >> word) {
            std::string tryLine = current;
            if (!tryLine.empty()) tryLine += " ";
            tryLine += word;
            if (!current.empty() && textWidth(tryLine, size, bold) > width) {
                lines.push_back(current);
                current = word;
            } else {
                current = tryLine;
            }
            while (textWidth(current, size, bold) > width && current.size() > 1) { // one very long word
                std::size_t cut = current.size() - 1;
                while (cut > 1 && textWidth(current.substr(0, cut), size, bold) > width) --cut;
                lines.push_back(current.substr(0, cut));
                current = current.substr(cut);
            }
        }
        if (!current.empty()) lines.push_back(current);
    }
    return lines;
}

void PdfDocument::newPage() { pages_.emplace_back(); }

std::string& PdfDocument::page() {
    if (pages_.empty()) newPage();
    return pages_.back();
}

void PdfDocument::text(double x, double y, const std::string& utf8, double size, bool bold, double gray) {
    page() += number(gray) + " g BT /" + std::string(bold ? "F2 " : "F1 ") + number(size) + " Tf " + number(x) + " " +
              number(height_ - y) + " Td (" + escapePdf(toWinAnsi(utf8)) + ") Tj ET\n";
}

void PdfDocument::line(double x1, double y1, double x2, double y2, double width, double gray) {
    page() += number(gray) + " G " + number(width) + " w " + number(x1) + " " + number(height_ - y1) + " m " +
              number(x2) + " " + number(height_ - y2) + " l S\n";
}

std::string zlibCompress(const std::string& data) {
    int length = 0;
    unsigned char* z = stbi_zlib_compress(reinterpret_cast<unsigned char*>(const_cast<char*>(data.data())),
                                          static_cast<int>(data.size()), &length, 8);
    if (!z) return "";
    std::string out(reinterpret_cast<char*>(z), static_cast<std::size_t>(length));
    STBIW_FREE(z);
    return out;
}

void PdfDocument::box(double x, double y, double w, double h, double width, double gray) {
    page() += number(gray) + " G " + number(width) + " w " + number(x) + " " + number(height_ - y - h) + " " +
              number(w) + " " + number(h) + " re S\n";
}

void PdfDocument::fill(double x, double y, double w, double h, double gray) {
    page() += number(gray) + " g " + number(x) + " " + number(height_ - y - h) + " " + number(w) + " " + number(h) +
              " re f\n";
}

int PdfDocument::addImage(int width, int height, const std::string& rgb) {
    if (width <= 0 || height <= 0 || rgb.size() != static_cast<std::size_t>(width) * height * 3) return -1;
    int length = 0;
    unsigned char* z = stbi_zlib_compress(reinterpret_cast<unsigned char*>(const_cast<char*>(rgb.data())),
                                          static_cast<int>(rgb.size()), &length, 6);
    if (!z) return -1;
    images_.push_back({width, height, std::string(reinterpret_cast<char*>(z), static_cast<std::size_t>(length))});
    STBIW_FREE(z);
    return static_cast<int>(images_.size()) - 1;
}

void PdfDocument::drawImage(int image, double x, double y, double w, double h) {
    if (image < 0 || image >= static_cast<int>(images_.size())) return;
    page() += "q " + number(w) + " 0 0 " + number(h) + " " + number(x) + " " + number(height_ - y - h) + " cm /Im" +
              std::to_string(image) + " Do Q\n";
}

void PdfDocument::clipBegin(double x, double y, double w, double h) {
    page() += "q " + number(x) + " " + number(height_ - y - h) + " " + number(w) + " " + number(h) + " re W n\n";
}

void PdfDocument::clipEnd() { page() += "Q\n"; }

std::string PdfDocument::bytes() const {
    std::vector<std::string> objects;
    const std::size_t n = pages_.empty() ? 1 : pages_.size();
    std::string kids;
    for (std::size_t i = 0; i < n; ++i) kids += std::to_string(5 + 2 * i) + " 0 R ";
    objects.emplace_back("<< /Type /Catalog /Pages 2 0 R >>");
    objects.push_back("<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(n) + " >>");
    objects.emplace_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    objects.emplace_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");
    // Pictures come after the pages: object 5 + 2n + k.
    std::string xobjects;
    for (std::size_t k = 0; k < images_.size(); ++k)
        xobjects += "/Im" + std::to_string(k) + " " + std::to_string(5 + 2 * n + k) + " 0 R ";
    const std::string resources = "<< /Font << /F1 3 0 R /F2 4 0 R >>" +
                                  (xobjects.empty() ? std::string() : " /XObject << " + xobjects + ">>") + " >>";
    for (std::size_t i = 0; i < n; ++i) {
        const std::string content = pages_.empty() ? std::string() : pages_[i];
        objects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + number(width_) + " " + number(height_) +
                          "] /Resources " + resources + " /Contents " + std::to_string(6 + 2 * i) + " 0 R >>");
        objects.push_back("<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content + "endstream");
    }
    for (const auto& im : images_)
        objects.push_back("<< /Type /XObject /Subtype /Image /Width " + std::to_string(im.width) + " /Height " +
                          std::to_string(im.height) +
                          " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /Length " +
                          std::to_string(im.data.size()) + " >>\nstream\n" + im.data + "\nendstream");
    std::string out = "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        offsets.push_back(out.size());
        out += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const std::size_t xref = out.size();
    out += "xref\n0 " + std::to_string(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (std::size_t off : offsets) {
        char buf[24];
        std::snprintf(buf, sizeof buf, "%010zu 00000 n \n", off);
        out += buf;
    }
    out += "trailer\n<< /Size " + std::to_string(objects.size() + 1) + " /Root 1 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return out;
}

// For the battle map generator (core/map_generator.h): stb's PNG writer lives here.
std::string encodePng(const std::vector<std::uint8_t>& rgba, int width, int height) {
    if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * height * 4) return "";
    int length = 0;
    unsigned char* png = stbi_write_png_to_mem(rgba.data(), width * 4, width, height, 4, &length);
    if (!png) return "";
    std::string out(reinterpret_cast<const char*>(png), static_cast<std::size_t>(length));
    STBIW_FREE(png);
    return out;
}

} // namespace dnd
