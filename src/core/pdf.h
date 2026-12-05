#pragma once

// A small PDF writer: Letter pages with text in Helvetica (regular and bold), lines and boxes. Enough for a
// printable character sheet without a PDF library. Text is UTF-8 and is written in the WinAnsi encoding
// (Latin-1 plus curly quotes, dashes and bullets); other characters become "?".

#include <string>
#include <vector>

namespace dnd {

class PdfDocument {
public:
    static constexpr double kWidth = 612, kHeight = 792; // US Letter, in points

    void newPage();
    // Text with its baseline at (x, y), measured from the top-left corner of the page.
    void text(double x, double y, const std::string& utf8, double size, bool bold = false, double gray = 0);
    void line(double x1, double y1, double x2, double y2, double width = 0.5, double gray = 0.6);
    void box(double x, double y, double w, double h, double width = 0.75, double gray = 0.45);
    void fill(double x, double y, double w, double h, double gray);
    // The width of a text in points, and the text broken into lines no wider than `width`.
    static double textWidth(const std::string& utf8, double size, bool bold = false);
    static std::vector<std::string> wrap(const std::string& utf8, double size, double width, bool bold = false);
    int pageCount() const { return static_cast<int>(pages_.size()); }
    std::string bytes() const; // the finished file

private:
    std::vector<std::string> pages_; // content streams
    std::string& page();
};

// UTF-8 to WinAnsi bytes (what the PDF fonts draw).
std::string toWinAnsi(const std::string& utf8);

} // namespace dnd
