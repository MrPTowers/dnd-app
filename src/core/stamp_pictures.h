#pragma once

// The pictures of a world map's stamps (#261). Drawing one takes up to a second or two, so threads draw them, each
// once for every size it's needed at, and they're kept. Also what puts them on the finished picture.

#include "core/map_labels.h"
#include "core/map_names.h"
#include "core/map_stamps.h"

#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dnd {

struct StampPicture {
    int w = 0, h = 0;                             // 0: there's no such stamp, or its file can't be read
    double scale = 1;                             // pixels for one unit of the drawing
    std::vector<std::vector<std::uint8_t>> level; // RGBA, each half the size of the one before
    PictureCorner corner;                         // of a building that isn't dressed as usual (fitPicture)
    double wide() const { return w / scale; }
    double tall() const { return h / scale; }
    std::size_t bytes() const;
};

struct StampKey {
    std::string id;
    int variant = 0;
    std::uint32_t color = 0;
    bool ink = false;   // the parchment look
    int scale = 1;      // 1, 2, 4, 8 or 16 pixels a unit
    float length = 0;   // of a scale bar, in units
    int parts = 0;      // of a scale bar
    int tall = 0;       // of a list of numbers, whose width is `length`
    bool above = false; // a building seen from straight above
    int turn = 0;       // which way it faces, in steps (turnStep)
    // In one of a city map's looks (#264).
    Weather weather = Weather::Plain;
    bool night = false;
    int light = 0;    // 1: only what shines, 2: only the light it throws
    int windows = 72; // how many are lit, in percent
    std::uint32_t lantern = 0;
    bool bare = false;        // a model without the shade at its foot (#547)
    int cast = 0;             // not the stamp but a shadow of its own: 1 soft, 2 long
    std::uint32_t ground = 0; // the land under it, for those that show some of it (#548)
    std::string text() const;
};
// `pixels`: how large it'll be shown, in pixels for one unit.
// `above`: the map is seen from straight above.
// `land`: the map it stands on, whose ground some stamps show.
StampKey stampKey(const MapStamp& s, PaintLook look, bool above, const MapScale& scale, double pixels,
                  const WorldPaint* land = nullptr);

// Of the shadow a stamp has instead of its usual one; empty without one.
std::optional<StampKey> shadowKey(const MapStamp& s, PaintLook look, bool above, const MapScale& scale, double pixels);
double shadowRoom(const MapStamp& s); // how much its picture has around the stamp's, in units
// The stamp as large as it was when that picture, so many units wide and tall, was made.
MapStamp shadowed(MapStamp s, double wide, double tall);

class StampPictures {
public:
    explicit StampPictures(int threads = 0); // 0: what the computer can spare
    ~StampPictures();
    StampPictures(const StampPictures&) = delete;
    StampPictures& operator=(const StampPictures&) = delete;

    void setFolder(const std::string& path); // of the user's own pictures; what's known of them is forgotten
    std::shared_ptr<const StampPicture> ready(const StampKey& key, bool first = false); // null until it's drawn
    std::shared_ptr<const StampPicture> get(const StampKey& key);                       // waits for it
    int waiting() const;
    void trim(std::size_t bytes); // forgets those not used for longest

private:
    struct Entry {
        StampKey key;
        std::shared_ptr<const StampPicture> picture;
        bool drawing = false;
        std::uint64_t used = 0;
    };
    void run();
    void finish(const std::string& name, int era, std::shared_ptr<const StampPicture> picture); // under mutex_
    mutable std::mutex mutex_;
    std::condition_variable wake_, done_;
    std::string folder_;
    int era_ = 0; // grows with setFolder: an older drawing isn't kept
    std::map<std::string, Entry> all_;
    std::vector<std::string> queue_; // the last goes first
    std::uint64_t clock_ = 0;
    bool stop_ = false;
    std::vector<std::thread> threads_;
};

// A picture with its smaller copies.
StampPicture stampPicture(std::vector<std::uint8_t> rgba, int w, int h, double scale);
// Lays a stamp on a part of the map's picture, which is `k` times the map's own size.
void placeStamp(std::vector<std::uint8_t>& rgba, const PaintRect& part, double k, const MapStamp& s,
                const StampPicture& picture, const std::uint32_t* color = nullptr); // `color`: of a letter

void placeShadow(std::vector<std::uint8_t>& rgba, const PaintRect& part, double k, const MapStamp& s,
                 const StampPicture& picture, bool above);

struct BorderPart {
    PaintRect rect;
    std::vector<std::uint8_t> rgba;
};
// Only the strips along the edges.
std::vector<BorderPart> drawMapBorder(int width, int height, PaintLook look, const MapBorder& border);

// How a city map looks (#264); a plain day without one of cityLooks().
struct MapDress {
    Weather weather = Weather::Plain;
    bool night = false;
    double windows = 0.72; // the share that's lit
};
// Everything over the painting: the stamps, the labels, then the border. `rgba` is the whole map at `k` times its size,
// its ground drawn for the same weather.
void drawOverPaint(std::vector<std::uint8_t>& rgba, int width, int height, double k, const WorldPaint& map,
                   const std::vector<MapStamp>& all, const std::vector<MapLabel>& labels, const MapBorder& border,
                   const MapScale& scale, StampPictures& pictures, const MapDress& dress = {});

} // namespace dnd
