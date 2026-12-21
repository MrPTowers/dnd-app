#include "core/battle_map_pdf.h"

#include "core/pdf.h"

#include <algorithm>
#include <cmath>

namespace dnd {

namespace {
constexpr double kInch = 72; // points
constexpr double kMaxPixelsPerInch = 150;

double pageWidth(const MapPrintOptions& o) { return o.a4 ? PdfDocument::kA4Width : PdfDocument::kWidth; }
double pageHeight(const MapPrintOptions& o) { return o.a4 ? PdfDocument::kA4Height : PdfDocument::kHeight; }
double margin(const MapPrintOptions& o) { return std::clamp(o.margin, 0.25, 1.0) * kInch; }

// The map picture as RGB over white, shrunk by a whole factor so it's at most kMaxPixelsPerInch.
std::string shrink(const std::string& rgba, int w, int h, int factor, int& outW, int& outH) {
    outW = std::max(1, w / factor);
    outH = std::max(1, h / factor);
    std::string rgb(static_cast<std::size_t>(outW) * outH * 3, '\0');
    for (int y = 0; y < outH; ++y)
        for (int x = 0; x < outW; ++x) {
            double sum[3] = {0, 0, 0};
            int n = 0;
            for (int dy = 0; dy < factor; ++dy)
                for (int dx = 0; dx < factor; ++dx) {
                    const int sx = x * factor + dx, sy = y * factor + dy;
                    if (sx >= w || sy >= h) continue;
                    const auto* p = reinterpret_cast<const unsigned char*>(rgba.data()) +
                                    (static_cast<std::size_t>(sy) * w + sx) * 4;
                    const double a = p[3] / 255.0;
                    for (int c = 0; c < 3; ++c) sum[c] += p[c] * a + 255 * (1 - a);
                    ++n;
                }
            for (int c = 0; c < 3; ++c)
                rgb[(static_cast<std::size_t>(y) * outW + x) * 3 + c] =
                    static_cast<char>(static_cast<unsigned char>(std::lround(sum[c] / std::max(1, n))));
        }
    return rgb;
}
} // namespace

namespace {
std::string rowLetters(int row) {
    std::string letters;
    for (int r = row + 1; r > 0; r = (r - 1) / 26)
        letters.insert(letters.begin(), static_cast<char>('A' + (r - 1) % 26));
    return letters;
}
} // namespace

std::string mapPageLabel(int row, int col) { return rowLetters(row) + std::to_string(col + 1); }

MapPrintLayout mapPrintLayout(int imageWidth, int imageHeight, const BattleMap& map, const MapPrintOptions& options) {
    MapPrintLayout l;
    if (imageWidth <= 0 || imageHeight <= 0 || map.cell < 1) return l;
    l.mapWidth = imageWidth / map.cell;
    l.mapHeight = imageHeight / map.cell;
    // Room for whole squares inside the margins (at least one).
    const double m = margin(options);
    l.tileCols = std::max(1, static_cast<int>(std::floor((pageWidth(options) - 2 * m) / kInch + 1e-9)));
    l.tileRows = std::max(1, static_cast<int>(std::floor((pageHeight(options) - 2 * m) / kInch + 1e-9)));
    // Pages start on the grid line at or before the picture's edge.
    const double ox = std::fmod(map.offsetX / map.cell, 1.0), oy = std::fmod(map.offsetY / map.cell, 1.0);
    l.startX = ox > 1e-9 ? ox - 1 : 0;
    l.startY = oy > 1e-9 ? oy - 1 : 0;
    l.cols = std::max(1, static_cast<int>(std::ceil((l.mapWidth - l.startX) / l.tileCols - 1e-9)));
    l.rows = std::max(1, static_cast<int>(std::ceil((l.mapHeight - l.startY) / l.tileRows - 1e-9)));
    return l;
}

std::string battleMapPdf(const BattleMap& map, int imageWidth, int imageHeight, const std::string& rgba,
                         const MapPrintOptions& options) {
    if (imageWidth <= 0 || imageHeight <= 0 || map.cell < 1 ||
        rgba.size() != static_cast<std::size_t>(imageWidth) * imageHeight * 4)
        return "";
    const MapPrintLayout l = mapPrintLayout(imageWidth, imageHeight, map, options);
    const double pw = pageWidth(options), ph = pageHeight(options), m = margin(options);
    PdfDocument pdf(pw, ph);
    const int factor = std::max(1, static_cast<int>(std::ceil(map.cell / kMaxPixelsPerInch - 1e-9)));
    int w = 0, h = 0;
    const std::string rgb = shrink(rgba, imageWidth, imageHeight, factor, w, h);
    const int picture = pdf.addImage(w, h, rgb);
    const std::string name = map.name.empty() ? std::string("Battle map") : map.name;
    const std::string paper = options.a4 ? "A4" : "Letter";

    // The assembly sheet: how the pages fit, and a square to check the printer's scale.
    pdf.newPage();
    pdf.text(m, m + 14, name, 16, true);
    const std::string summary = std::to_string(l.pages()) + (l.pages() == 1 ? " page" : " pages") + " (" +
                                std::to_string(l.cols) + " across, " + std::to_string(l.rows) + " down), " + paper +
                                ", 1-inch squares.";
    pdf.text(m, m + 32, summary, 9.5, false, 0.2);
    double y = m + 46;
    for (const auto& line : PdfDocument::wrap(
             "Print at 100% (\"Actual size\", not \"Fit to page\"), then check that the square below measures 1 "
             "inch. Cut each page along its crop marks and tape the pages together as shown, each label at its "
             "page's top left.",
             9, pw - 2 * m)) {
        pdf.text(m, y, line, 9, false, 0.35);
        y += 12;
    }
    pdf.box(m, y + 4, kInch, kInch, 1, 0);
    pdf.text(m + kInch + 8, y + 4 + kInch / 2 + 3, "1 inch", 9, false, 0.35);
    const double top = y + kInch + 22;
    // The pages as a grid over a small copy of the map.
    const double totalW = l.cols * l.tileCols, totalH = l.rows * l.tileRows; // inches
    const double scale = std::min((pw - 2 * m) / totalW, (ph - m - top) / totalH);
    const double gx = m + ((pw - 2 * m) - totalW * scale) / 2, gy = top;
    pdf.clipBegin(gx, gy, totalW * scale, totalH * scale);
    pdf.drawImage(picture, gx - l.startX * scale, gy - l.startY * scale, l.mapWidth * scale, l.mapHeight * scale);
    pdf.clipEnd();
    for (int r = 0; r < l.rows; ++r)
        for (int c = 0; c < l.cols; ++c) {
            const double x = gx + c * l.tileCols * scale, yy = gy + r * l.tileRows * scale;
            const double tw = l.tileCols * scale, th = l.tileRows * scale;
            pdf.box(x, yy, tw, th, 1.2, 0);
            const std::string label = mapPageLabel(r, c);
            const double size = std::clamp(std::min(tw, th) / 3.5, 7.0, 22.0);
            const double lw = PdfDocument::textWidth(label, size, true);
            pdf.fill(x + (tw - lw) / 2 - 3, yy + th / 2 - size * 0.8, lw + 6, size * 1.1, 1);
            pdf.text(x + (tw - lw) / 2, yy + th / 2 + size * 0.1, label, size, true);
        }

    // The room key (#510), after the assembly sheet.
    if (options.roomKey && !options.rooms.empty()) {
        pdf.newPage();
        pdf.text(m, m + 14, name + ": room key", 16, true);
        double ky = m + 36;
        for (const auto& room : options.rooms) {
            const std::string head = room.number + (room.name.empty() ? "" : ". " + room.name);
            const auto lines = PdfDocument::wrap(room.key.empty() ? "(empty)" : room.key, 9.5, pw - 2 * m - 24);
            if (ky + 14 + lines.size() * 12.5 > ph - m) {
                pdf.newPage();
                ky = m + 14;
            }
            pdf.text(m, ky, head, 10.5, true);
            ky += 14;
            for (const auto& line : lines) {
                pdf.text(m + 12, ky, line, 9.5, false, room.key.empty() ? 0.5 : 0.15);
                ky += 12.5;
            }
            ky += 6;
        }
    }

    // The pages. Each one centres its squares on the paper.
    const double tw = l.tileCols * kInch, th = l.tileRows * kInch;
    const double x0 = (pw - tw) / 2, y0 = (ph - th) / 2;
    for (int r = 0; r < l.rows; ++r)
        for (int c = 0; c < l.cols; ++c) {
            pdf.newPage();
            const double mapX = l.startX + c * l.tileCols, mapY = l.startY + r * l.tileRows; // inches
            // The part of the map on this page (the last pages can run past the map's edge).
            const double left = std::max(0.0, -mapX), topIn = std::max(0.0, -mapY);
            const double right = std::min<double>(l.tileCols, l.mapWidth - mapX);
            const double bottom = std::min<double>(l.tileRows, l.mapHeight - mapY);
            if (right > left && bottom > topIn) {
                pdf.clipBegin(x0 + left * kInch, y0 + topIn * kInch, (right - left) * kInch, (bottom - topIn) * kInch);
                pdf.drawImage(picture, x0 - mapX * kInch, y0 - mapY * kInch, l.mapWidth * kInch, l.mapHeight * kInch);
                pdf.clipEnd();
                // Grid lines on every whole inch of the page, where there's map.
                for (int i = 0; i <= l.tileCols; ++i)
                    if (i >= left - 1e-9 && i <= right + 1e-9)
                        pdf.line(x0 + i * kInch, y0 + topIn * kInch, x0 + i * kInch, y0 + bottom * kInch, 0.5, 0.15);
                for (int j = 0; j <= l.tileRows; ++j)
                    if (j >= topIn - 1e-9 && j <= bottom + 1e-9)
                        pdf.line(x0 + left * kInch, y0 + j * kInch, x0 + right * kInch, y0 + j * kInch, 0.5, 0.15);
            }
            // Room numbers (#510): a white box with the number, where it falls on this page.
            if (options.roomNumbers)
                for (const auto& room : options.rooms) {
                    const double ix = map.offsetX / map.cell + room.x - mapX,
                                 iy = map.offsetY / map.cell + room.y - mapY;
                    if (ix < left || ix > right || iy < topIn || iy > bottom) continue;
                    const double size = 13, lw = PdfDocument::textWidth(room.number, size, true);
                    const double bw = std::max(lw + 8, 20.0), bh = 18;
                    const double bx = x0 + ix * kInch - bw / 2, by = y0 + iy * kInch - bh / 2;
                    pdf.fill(bx, by, bw, bh, 1);
                    pdf.box(bx, by, bw, bh, 1.2, 0);
                    pdf.text(bx + (bw - lw) / 2, by + bh / 2 + size * 0.35, room.number, size, true);
                }
            // Crop marks: short lines in the margin, in line with the page's cut edges.
            if (options.cropMarks) {
                const double gap = 4, len = std::min(18.0, std::min(x0, y0) - gap - 2);
                if (len > 3)
                    for (const double cx : {x0, x0 + tw})
                        for (const double cy : {y0, y0 + th}) {
                            const double sx = cx == x0 ? -1 : 1, sy = cy == y0 ? -1 : 1;
                            pdf.line(cx + sx * gap, cy, cx + sx * (gap + len), cy, 0.5, 0);
                            pdf.line(cx, cy + sy * gap, cx, cy + sy * (gap + len), 0.5, 0);
                        }
            }
            // The label above the page's top left, and where it goes.
            const std::string label = mapPageLabel(r, c);
            const double ly = std::max(9.0, y0 - 6);
            pdf.text(x0 + 22, ly, label, 9, true);
            pdf.text(x0 + 22 + PdfDocument::textWidth(label + "  ", 9, true), ly,
                     name + ", row " + rowLetters(r) + " of " + rowLetters(l.rows - 1) + ", column " +
                         std::to_string(c + 1) + " of " + std::to_string(l.cols),
                     7, false, 0.4);
        }
    return pdf.bytes();
}

} // namespace dnd
