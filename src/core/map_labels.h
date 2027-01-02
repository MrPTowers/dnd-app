#pragma once

// Names written on a world map (#261): labels that bend along an arc, the text on banners and scrolls, and the
// numbers of a scale bar. Every letter is a small white picture (stamp_pictures.h) that is laid on the map like a
// stamp and colored there, so changing a label draws nothing anew.

#include "core/map_route.h"
#include "core/map_stamps.h"
#include "core/world_paint.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

struct MapFont {
    const char* id; // in the file
    const char* name;
    const char* file; // in assets/fonts
};
const std::vector<MapFont>& mapFonts();

struct LabelStyle {
    const char* id;
    const char* name;
    const char* font;
    double size, spacing;
    std::uint32_t color, outline;       // on a painted map
    std::uint32_t inkColor, inkOutline; // on an ink map
};
const std::vector<LabelStyle>& labelStyles();
const LabelStyle& labelStyle(const std::string& id); // the first when there's no such style

inline constexpr double kSmallestLabel = 10, kLargestLabel = 600, kLeastSpacing = -0.08, kMostSpacing = 4,
                        kMostBend = 3.6;
inline constexpr int kWidestOutline = 14;
inline constexpr int kGlow = 100; // a letter's variant, when its outline is a soft glow: this and how wide it is

struct MapLabel {
    std::string text; // may have more than one line
    std::string style = "region", font = "fell-caps";
    double x = 0, y = 0;                         // the middle of its line, in map pixels
    double size = 90;                            // of its letters, in map pixels
    double spacing = 0;                          // more room between letters, in their own size
    double bend = 0;                             // the arc it lies along, in radians: above 0 its middle is highest
    double turn = 0;                             // radians, clockwise
    std::optional<std::uint32_t> color, outline; // unless they're the style's
    int outlineWide = 5;                         // in hundredths of the letters' size
    bool glow = false;                           // the outline fades out (#548); new labels have it
    std::string note;                            // it's a place with this note ("" = none)
    std::string city;                            // that place's city map, picked by hand (MapPlace::city)

    bool operator==(const MapLabel& o) const;
};
MapLabel newLabel(const std::string& style);
std::uint32_t labelColor(const MapLabel& l, PaintLook look);
std::uint32_t labelOutline(const MapLabel& l, PaintLook look);

// One letter's picture on the map: `at` is a stamp whose id is the letter's.
struct Letter {
    MapStamp at;
    std::uint32_t color = 0;
};
inline constexpr const char* kLetter = "letter:"; // then the font and the letter's number; its variant is the outline
// All outlines first, then the letters, so no outline covers the letter before it.
std::vector<Letter> labelLetters(const MapLabel& l, PaintLook look);
// What's written on a stamp: a banner's or scroll's text, a scale bar's numbers.
std::vector<Letter> stampLetters(const MapStamp& s, PaintLook look, const MapScale& scale);
bool takesText(const std::string& stampId);
Letter discLetter(double x, double y, double radius, std::uint32_t color); // a filled circle

// The arc its letters lie along: both ends and the middle, for the handles.
struct LabelLine {
    std::pair<double, double> from, middle, to;
    double long_ = 0; // along the arc
};
LabelLine labelLine(const MapLabel& l);
// Its far end (or near one) pulled to a place, while the other stays: it turns, and its letters spread or close up.
void pullLabel(MapLabel& l, bool farEnd, double x, double y);
// Bent so that its middle comes as near as it can to a place, while its ends stay on their line.
void bendLabel(MapLabel& l, double x, double y);
bool labelAt(const MapLabel& l, double x, double y, double slack);
StampBox labelBox(const MapLabel& l);

// A letter's picture, white, `scale` pixels for a hundredth of its size. For stamp_pictures.
stamps::Model::Picture drawLetter(const std::string& id, int outline, int scale);

// The places that linked labels make on the published map. `made`: those of the last time, which follow their labels
// or go; the user's own stay as they are. A town's name counts for the town beside it.
std::vector<MapPlace> labelPlaces(const std::vector<MapLabel>& labels, const std::vector<MapStamp>& all);
// The same of regions with a name and a note (#262), but for those whose note a label has already.
std::vector<MapPlace> regionPlaces(const std::vector<MapRegion>& regions, const std::vector<MapLabel>& labels);
// And of stamps with a note on a world map (#263).
std::vector<MapPlace> stampPlaces(const std::vector<MapStamp>& all, const std::vector<MapLabel>& labels);
// A city map picked on the World page stays, unless it's changed on the label since.
std::vector<MapPlace> mergeLabelPlaces(const std::vector<MapPlace>& now, const std::vector<MapPlace>& made,
                                       const std::vector<MapPlace>& fresh);

} // namespace dnd
