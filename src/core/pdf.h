#pragma once

// A small PDF writer: pages (US Letter unless told otherwise) with text in Helvetica (regular and bold), lines,
// boxes and pictures. Enough for a printable character sheet or a tiled battle map without a PDF library. Text is UTF-8
// and is written in the WinAnsi encoding (Latin-1 plus curly quotes, dashes and bullets); other characters become "?".

#include <string>
#include <vector>

namespace dnd {

// Data packed with zlib (with its header and checksum); "" when it can't be.
std::string zlibCompress(const std::string& data);

class PdfDocument {
public:
    static constexpr double kWidth = 612, kHeight = 792;           // US Letter, in points
    static constexpr double kA4Width = 595.28, kA4Height = 841.89; // A4

    explicit PdfDocument(double width = kWidth, double height = kHeight) : width_(width), height_(height) {}
    double width() const { return width_; }
    double height() const { return height_; }

    void newPage();
    // Text with its baseline at (x, y), measured from the top-left corner of the page.
    void text(double x, double y, const std::string& utf8, double size, bool bold = false, double gray = 0);
    void line(double x1, double y1, double x2, double y2, double width = 0.5, double gray = 0.6);
    void box(double x, double y, double w, double h, double width = 0.75, double gray = 0.45);
    void fill(double x, double y, double w, double h, double gray);
    // A picture (8-bit RGB, 3 bytes a pixel, rows top to bottom), stored once however often it's drawn; returns
    // its number for drawImage, or -1 if the size doesn't match.
    int addImage(int width, int height, const std::string& rgb);
    void drawImage(int image, double x, double y, double w, double h);
    // Drawing between these stays inside the rectangle.
    void clipBegin(double x, double y, double w, double h);
    void clipEnd();
    // The width of a text in points, and the text broken into lines no wider than `width`.
    static double textWidth(const std::string& utf8, double size, bool bold = false);
    static std::vector<std::string> wrap(const std::string& utf8, double size, double width, bool bold = false);
    std::string bytes() const; // the finished file

private:
    double width_, height_;
    std::vector<std::string> pages_; // content streams
    struct Image {
        int width, height;
        std::string data; // zlib-compressed RGB
    };
    std::vector<Image> images_;
    std::string& page();
};

// UTF-8 to WinAnsi bytes (what the PDF fonts draw).
std::string toWinAnsi(const std::string& utf8);

} // namespace dnd
