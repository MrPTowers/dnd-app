// The map maker's files (#260): the vault's maps, opening and saving them, and publishing one as a picture with its
// note.

#include "ui/map_maker_internal.h"

#include "core/building_maps.h"
#include "core/campaign.h"
#include "core/note_links.h"
#include "core/text.h"
#include "core/world_paint_paths.h"
#include "ui/campaign_store.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/world_view.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <random>

namespace MyApp::mm {

namespace fs = std::filesystem;

namespace {

constexpr double kSaveAfter = 3.0; // seconds without a change

std::string absolute(const std::string& rel) { return vaultStore().index().absolutePath(rel); }
bool exists(const std::string& rel) { return dnd::fileStamp(absolute(rel)).exists; }
std::string inFolder(const std::string& folder, const std::string& file) {
    return folder.empty() ? file : folder + "/" + file;
}
std::string folderOf(const std::string& rel) {
    const auto slash = rel.rfind('/');
    return slash == std::string::npos ? "" : rel.substr(0, slash);
}

// A name no file with one of these endings has yet: "Sagar", "Sagar 2"...
std::string freeName(const std::string& folder, const std::string& wanted, const std::vector<std::string>& endings) {
    std::string base = dnd::safeNoteName(dnd::trim(wanted));
    if (base.empty()) base = "World map";
    for (int n = 1;; ++n) {
        std::string name = base;
        if (n > 1) name.append(" ").append(std::to_string(n));
        if (std::none_of(endings.begin(), endings.end(), [&](const std::string& end) {
                return exists(inFolder(folder, std::string(name).append(end)));
            }))
            return name;
    }
}

Listed readListed(const std::string& rel, const std::string& file) {
    const auto bytes = dnd::readFile(file);
    auto map = bytes ? dnd::parseWorldMap(*bytes, true) : std::nullopt;
    Listed l;
    l.rel = rel;
    l.name = fs::u8path(rel).stem().u8string(); // the file's name: it may have been renamed outside the app
    if (map) {
        l.newer = map->newer;
        l.image = map->image;
        l.city = map->paint.townUnit > 0;
        l.town = map->town;
        l.towns = dnd::townStamps(*map);
        l.miles = map->scale.valid() ? map->scale.miles(map->paint.width) : 0;
        l.width = map->paint.width;
        l.height = map->paint.height;
        l.preview = std::move(map->preview);
    }
    return l;
}

// The maps in the folder and inside it, and the world's `others`.
std::vector<Listed> readList(const std::string& root, const std::string& folder, std::set<std::string> others) {
    std::vector<Listed> out;
    std::error_code ec;
    const fs::path top = fs::u8path(folder.empty() ? root : root + "/" + folder);
    for (fs::recursive_directory_iterator it(top, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().filename().u8string().front() == '.') { // Obsidian's and the backups
            it.disable_recursion_pending();
            continue;
        }
        if (it->path().extension().u8string() != dnd::kWorldMapExtension) continue;
        const std::string rel = inFolder(folder, it->path().lexically_relative(top).generic_u8string());
        out.push_back(readListed(rel, it->path().u8string()));
        others.erase(rel);
    }
    for (const auto& rel : others) {
        const std::string file = inFolder(root, rel);
        if (fs::exists(fs::u8path(file), ec)) out.push_back(readListed(rel, file));
    }
    std::sort(out.begin(), out.end(),
              [](const Listed& a, const Listed& b) { return dnd::toLower(a.name) < dnd::toLower(b.name); });
    return out;
}

Texture previewTexture(const dnd::MapPreview& p) {
    if (p.rgb.empty()) return {};
    std::vector<unsigned char> rgba;
    rgba.reserve(p.rgb.size() / 3 * 4);
    for (std::size_t i = 0; i + 2 < p.rgb.size(); i += 3)
        rgba.insert(rgba.end(), {p.rgb[i], p.rgb[i + 1], p.rgb[i + 2], 255});
    const Texture t = CreateDrawnTexture(p.width, p.height, 1);
    UpdateDrawnTexture(t, 0, 0, 0, p.width, p.height, rgba.data());
    return t;
}

void startSave(Editor& e) {
    if (e.map.newer) { // whatever asked for it: it would lose what this version doesn't know (#561)
        e.savedSerial = e.serial;
        e.changedAt = -1;
        return;
    }
    auto copy = std::make_shared<dnd::WorldMapFile>(e.map);
    copy->preview = e.mini;
    e.savedSerial = e.serial;
    e.changedAt = -1;
    e.saving = std::async(std::launch::async, [copy, pictures = state().pictures, level = e.miniLevel, path = e.path,
                                               stamp = e.stamp, out = &e.savingStamp] {
        const auto stamps = dnd::withLights(copy->paint, copy->stamps, copy->lights);
        if (!stamps.empty() || !copy->labels.empty() ||
            copy->border.style >= 0) { // the small picture on the start screen has them too
            dnd::MapPreview& p = copy->preview;
            std::vector<std::uint8_t> rgba(p.rgb.size() / 3 * 4, 255);
            for (std::size_t i = 0; i < p.rgb.size() / 3; ++i) std::copy_n(&p.rgb[i * 3], 3, &rgba[i * 4]);
            dnd::drawOverPaint(rgba, p.width, p.height, 1.0 / (1 << level), copy->paint, stamps, copy->labels,
                               copy->border, copy->scale, *pictures);
            for (std::size_t i = 0; i < p.rgb.size() / 3; ++i) std::copy_n(&rgba[i * 4], 3, &p.rgb[i * 3]);
        }
        std::string error;
        const auto result = dnd::saveIfUnchanged(path, dnd::serializeWorldMap(*copy), stamp, out, &error);
        return std::pair{result, error};
    });
}

// What the buildings' battle maps are, to see whether any changed.
std::string battlesOf(const dnd::WorldMapFile& map) {
    std::string all;
    for (std::size_t i = 0; i < map.stamps.size(); ++i)
        for (const auto& b : map.stamps[i].battles) all.append(std::to_string(i)).append(b).append("\n");
    return all;
}

// A building's battle map is on the World page at once, without publishing again (#264).
void battlesToNote(Editor& e) {
    const std::string now = battlesOf(e.map);
    if (now == e.battles) return;
    e.battles = now;
    if (e.map.note.empty() || !vaultStore().ready()) return;
    const std::string path = absolute(e.map.note);
    const auto text = dnd::readFile(path);
    auto places = text ? dnd::findMapBlock(*text) : std::nullopt;
    if (!places || places->map != e.map.image) return;
    int missing = 0;
    if (dnd::battleMapsToPlaces(e.map.stamps, places->places, &missing) &&
        SaveOrToast(path, dnd::setMapBlock(*text, *places), "the map's note"))
        vaultStore().refreshSoon();
    if (missing > 0) Toast("Publish the map again to open that battle map from the World page", ToastKind::Info);
}

// A change to a map's file: in the editor when it's open there.
void changeMap(State& s, const std::string& rel, const std::function<bool(dnd::WorldMapFile&)>& how) {
    Editor& e = s.ed;
    if (e.open() && e.rel == rel) {
        if (!how(e.map)) return;
        e.battles = battlesOf(e.map); // the note has it already
        touch(e);
        saveNow(s);
        return;
    }
    const auto bytes = dnd::readFile(absolute(rel));
    auto map = bytes ? dnd::parseWorldMap(*bytes) : std::nullopt;
    if (map && map->newer) {
        Toast(rel + " was made by a newer version of DnD Toolbox, so it stays as it is", ToastKind::Warning);
        return;
    }
    if (map && how(*map)) SaveOrToast(absolute(rel), dnd::serializeWorldMap(*map), "the map");
}

void finishSave(State& s) {
    Editor& e = s.ed;
    const auto [result, error] = e.saving.get();
    s.listDirty = true;
    if (result == dnd::SaveResult::Saved) {
        e.stamp = e.savingStamp;
        battlesToNote(e);
        return;
    }
    if (result == dnd::SaveResult::Conflict) { // changed on another computer meanwhile: keep both
        const std::string folder = folderOf(e.rel);
        const std::string name = freeName(folder, e.map.name + " (this computer)", {dnd::kWorldMapExtension});
        e.rel = inFolder(folder, name + dnd::kWorldMapExtension);
        e.path = absolute(e.rel);
        e.map.name = name;
        e.stamp = {};
        touch(e);
        Toast("The map also changed on another computer. Yours goes on as " + name + ".", ToastKind::Warning);
        return;
    }
    touch(e); // tried again a few seconds later
    static double told = -100;
    if (ImGui::GetTime() - told > 60) {
        told = ImGui::GetTime();
        Toast("Couldn't save the map: " + error, ToastKind::Error);
    }
}

// Cells of the size the route window would take, about 128 across.
dnd::TerrainGrid travelGrid(const dnd::WorldMapFile& m) {
    return dnd::travelTerrainGrid(m, std::max(16, (std::max(m.paint.width, m.paint.height) + 1024) / 2048 * 16));
}

// Writes the published map's note: a new one, or only the block of the one there is.
bool writeNote(Editor& e, const std::vector<std::string>& looks) {
    const dnd::VaultIndex& index = vaultStore().index();
    const auto text = dnd::readFile(index.absolutePath(e.map.note));
    const auto old = text ? dnd::findMapBlock(*text) : std::nullopt;
    dnd::MapPlaces places = old ? *old : dnd::MapPlaces{};
    dnd::followNotes(index, places, e.map.note);
    dnd::followNotes(index, e.map, e.map.note);
    places.map = e.map.image;
    places.players = e.map.playersImage;
    // Only those drawn just now: an older one may show the players what's hidden from them since.
    places.looks = e.map.looks;
    places.looks.erase(
        std::remove_if(places.looks.begin(), places.looks.end(),
                       [&](const auto& l) { return std::find(looks.begin(), looks.end(), l.look) == looks.end(); }),
        places.looks.end());
    places.town = e.map.town;
    if (e.map.scale.valid()) places.scale = e.map.scale;
    places.terrain = dnd::mergeTravelTerrain(places.terrain, e.map.filled, travelGrid(e.map));
    auto linked = dnd::labelPlaces(e.map.labels, e.map.stamps);
    for (auto& place : dnd::regionPlaces(e.map.paint.regions, e.map.labels)) linked.push_back(std::move(place));
    for (auto& place : dnd::stampPlaces(e.map.stamps, e.map.labels))
        if (std::none_of(linked.begin(), linked.end(), [&](const auto& p) { return p.note == place.note; }))
            linked.push_back(std::move(place));
    // The numbered buildings are the map's alone; those with only a name and a note go with the labels' places.
    const auto byNumber = [](const dnd::MapPlace& p) { return p.number > 0; };
    std::vector<dnd::MapPlace> numbers = dnd::buildingPlaces(e.map.stamps);
    const auto rest = std::stable_partition(numbers.begin(), numbers.end(), byNumber);
    linked.insert(linked.end(), rest, numbers.end());
    numbers.erase(rest, numbers.end());
    for (auto& place : dnd::partPlaces(partsThere(e.map), linked)) linked.push_back(std::move(place));
    if (!e.map.partOf.empty() && !e.map.town.empty()) // a district's own map isn't a place on itself (#264)
        linked.erase(std::remove_if(linked.begin(), linked.end(), [&](const auto& p) { return p.note == e.map.town; }),
                     linked.end());
    auto& now = places.places;
    now.erase(std::remove_if(now.begin(), now.end(), byNumber), now.end());
    now = dnd::mergeLabelPlaces(now, e.map.placed, linked);
    now.insert(now.end(), numbers.begin(), numbers.end());
    for (const auto& [name, id] : e.map.noteIds) places.noteIds[name] = id;
    // They're written on the map.
    if (!old && (!e.map.labels.empty() || !numbers.empty())) places.hideNames = true;
    const std::string note = old ? dnd::updateMapNote(*text, places) : dnd::mapNoteText(places);
    if (!SaveOrToast(index.absolutePath(e.map.note), note, "the map's note")) return false;
    WantRoutesNote();
    e.map.placed = linked;
    return true;
}

// The published city's note gets the place of a district map that was just made, without publishing again (#264).
void partsToNote(Editor& e) {
    if (e.map.note.empty()) return;
    const std::string path = absolute(e.map.note);
    const auto text = dnd::readFile(path);
    auto places = text ? dnd::findMapBlock(*text) : std::nullopt;
    if (!places || places->map != e.map.image) return;
    auto& all = places->places;
    bool any = false;
    for (auto& place : dnd::partPlaces(partsThere(e.map), all)) {
        if (std::any_of(all.begin(), all.end(), [&](const auto& p) { return p.city == place.city; })) continue;
        all.push_back(place);
        e.map.placed.push_back(std::move(place)); // the next time it's published it's the map's own
        any = true;
    }
    for (const auto& [name, id] : e.map.noteIds) places->noteIds[name] = id;
    if (any && SaveOrToast(path, dnd::updateMapNote(*text, *places), "the map's note")) vaultStore().refreshSoon();
}

// The start screen's picture of a new district map, until it's drawn: that part of the city's.
dnd::MapPreview partPreview(const Editor& e, const dnd::PartBox& box, const dnd::WorldPaint& m) {
    const int level = previewLevel(m), w = m.width >> level, h = m.height >> level;
    dnd::MapPreview out{w, h, std::vector<std::uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3)};
    if (e.mini.width < 1 || e.mini.height < 1) return {};
    const auto from = [](double start, double size, int i, int count, double scale, int most) {
        return std::clamp(static_cast<int>((start + size * (i + 0.5) / count) / scale), 0, most - 1);
    };
    const double scale = 1 << e.miniLevel;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int at = from(box.y, box.h, y, h, scale, e.mini.height) * e.mini.width +
                           from(box.x, box.w, x, w, scale, e.mini.width);
            std::copy_n(&e.mini.rgb[static_cast<std::size_t>(at) * 3], 3,
                        &out.rgb[static_cast<std::size_t>(y * w + x) * 3]);
        }
    return out;
}

// A map's file has another name: the maps and notes that lead to it follow.
void followMap(const std::string& from, const std::string& to) {
    const dnd::VaultIndex& index = vaultStore().index();
    const auto leads = [&](const dnd::FileLink& l) { return l.target == from; };
    const auto edit = [&](const dnd::FileLink& l) { return leads(l) ? to : l.target; };
    for (const auto& note : index.notes()) {
        if (std::none_of(note.blockLinks.begin(), note.blockLinks.end(), leads)) continue;
        const std::string path = index.absolutePath(note.path);
        if (const auto text = dnd::readFile(path)) SaveOrToast(path, dnd::editNoteLinks(*text, edit), "a map's note");
    }
    for (const auto& file : index.mapFiles()) {
        if (std::none_of(file.links.begin(), file.links.end(), leads)) continue;
        const std::string path = absolute(file.path == from ? to : file.path);
        if (const auto bytes = dnd::readFile(path)) SaveOrToast(path, dnd::editWorldMapLinks(*bytes, edit), "a map");
    }
    vaultStore().refreshSoon();
}

// The finished picture, drawn and written on a thread, and with `looks` the ones of those after it.
// `players`: where the one without what's hidden from them goes, "" for none.
std::future<Published> writePicture(const Editor& e, const std::string& path, const std::string& players = "",
                                    const std::vector<dnd::LookPicture>& looks = {},
                                    std::shared_ptr<PublishProgress> progress = nullptr) {
    auto map = std::make_shared<dnd::WorldMapFile>(e.map);
    return std::async(std::launch::async, [map, pictures = state().pictures, path, players, looks, progress] {
        Published done;
        dnd::WorldPaint& paint = map->paint;
        const auto all = dnd::withLights(paint, map->stamps, map->lights);
        const auto shown = dnd::forPlayers(all, paint);
        const dnd::PaintRect whole{0, 0, paint.width, paint.height};
        auto bare = dnd::drawWorldPaint(paint, whole);
        // One picture is written while the next is drawn.
        std::future<std::string> writing;
        const auto written = [&] {
            if (!writing.valid()) return;
            if (const std::string error = writing.get(); done.error.empty()) done.error = error;
        };
        const auto write = [&](std::vector<std::uint8_t> pixels, const std::vector<dnd::MapStamp>& stamps,
                               const std::string& to, const dnd::MapDress& dress) {
            dnd::drawOverPaint(pixels, paint.width, paint.height, 1, paint, stamps, map->labels, map->border,
                               map->scale, *pictures, dress);
            written();
            if (!done.error.empty()) return;
            writing = std::async(std::launch::async, [px = std::move(pixels), to, w = paint.width, h = paint.height] {
                std::string error;
                const std::string png = dnd::encodeMapPng(px, w, h);
                if (png.empty())
                    error = "the picture is too large";
                else
                    dnd::writeFileAtomic(to, png, &error);
                return error;
            });
        };
        // The last use of a ground takes it: a Large one is hundreds of megabytes.
        const auto both = [&](const std::string& mine, const std::string& theirs, const dnd::MapDress& dress,
                              bool last) {
            if (!theirs.empty()) write(bare, shown, theirs, dress);
            if (done.error.empty()) write(last ? std::exchange(bare, {}) : bare, all, mine, dress);
            if (progress) ++progress->drawn;
        };
        const auto weatherOf = [&](std::size_t i) {
            const dnd::CityLook* l = i < looks.size() ? dnd::cityLook(looks[i].look) : nullptr;
            return l ? l->weather : dnd::Weather::Plain;
        };
        both(path, players, {}, looks.empty() || weatherOf(0) != dnd::Weather::Plain);
        for (std::size_t i = 0; i < looks.size() && done.error.empty() && !(progress && progress->stop); ++i) {
            const dnd::CityLook* l = dnd::cityLook(looks[i].look);
            if (!l) continue;
            if (bare.empty()) {
                paint.weather = l->weather;
                bare = dnd::drawWorldPaint(dnd::paint::seasonGround(paint), whole);
            }
            both(absolute(looks[i].image), looks[i].players.empty() ? "" : absolute(looks[i].players),
                 {l->weather, l->night, map->lights.windows}, i + 1 == looks.size() || weatherOf(i + 1) != l->weather);
            if (done.error.empty()) done.looks.push_back(looks[i].look);
        }
        written();
        return done;
    });
}

void finishExport(Editor& e) {
    const Published done = e.exporting.get();
    if (done.error.empty())
        Toast("Saved the picture", ToastKind::Success);
    else
        Toast("Couldn't save the picture: " + done.error, ToastKind::Error);
}

void finishPublish(State& s) {
    Editor& e = s.ed;
    const Published done = e.publishing.get();
    if (!done.error.empty()) {
        Toast("Couldn't publish the map: " + done.error, ToastKind::Error);
        return;
    }
    if (!writeNote(e, done.looks)) return;
    e.map.filled = travelGrid(e.map);
    touch(e);
    if (const std::size_t count = e.unwanted.size(); count > 0) {
        const UndoableDelete undo(count == 1 ? "Removed a picture" : "Removed " + std::to_string(count) + " pictures");
        for (const std::string& rel : std::exchange(e.unwanted, {}))
            if (exists(rel) && !dnd::removeFile(absolute(rel))) Toast("Couldn't remove " + rel, ToastKind::Error);
    }
    vaultStore().refreshSoon();
    if (done.looks.size() < e.map.looks.size()) {
        Toast("Published " + e.map.name + ", but not all its looks: publish it again for the others",
              ToastKind::Warning);
        return;
    }
    const std::string where = folderOf(e.map.image).empty() ? "the vault" : folderOf(e.map.image);
    const std::string looks = done.looks.empty() ? "" : " in " + std::to_string(done.looks.size() + 1) + " looks";
    Toast("Published " + e.map.name + looks +
              (e.map.playersImage.empty() ? ": the picture and its note are in "
                                          : ": your picture, the players' and the note are in ") +
              where,
          ToastKind::Success);
}

bool ready(const std::future<Published>& f) {
    return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

} // namespace

State& state() {
    static State s = [] {
        State fresh;
        for (std::size_t i = 0; i < fresh.nextPaths.size(); ++i)
            fresh.nextPaths[i] = dnd::newPath(static_cast<dnd::PathKind>(i));
        fresh.pictures = std::make_shared<dnd::StampPictures>();
        return fresh;
    }();
    return s;
}

void touch(Editor& e) {
    if (e.map.newer) return; // never saved (#561)
    ++e.serial;
    e.changedAt = ImGui::GetTime();
}

void refreshList(State& s) {
    if (s.listing.valid() && s.listing.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        for (auto& l : s.list) FreeDrawnTexture(l.texture);
        s.list = s.listing.get();
        for (auto& l : s.list) l.texture = previewTexture(l.preview);
    }
    // The folder's time changes with whatever is added or taken away: by Undo, by syncing, by hand.
    if (const double now = ImGui::GetTime(); now - s.checkedAt > 1) {
        s.checkedAt = now;
        std::error_code ec;
        std::int64_t time = fs::last_write_time(fs::u8path(absolute(s.folder)), ec).time_since_epoch().count();
        for (const auto& m : vaultStore().index().mapFiles()) time = time * 31 + m.stamp.modified;
        if (!ec && time != s.folderTime) {
            s.folderTime = time;
            s.listDirty = true;
        }
    }
    if (s.listing.valid() || !s.listDirty) return;
    s.listDirty = false;
    std::set<std::string> others;
    for (const auto& m : vaultStore().index().mapFiles())
        if (InShownWorld(m.path)) others.insert(m.path);
    s.listing = std::async(std::launch::async, readList, vaultStore().index().root(), s.folder, std::move(others));
}

bool openMap(State& s, const std::string& rel) {
    closeMap(s);
    const auto bytes = dnd::readFile(absolute(rel));
    auto map = bytes ? dnd::parseWorldMap(*bytes) : std::nullopt;
    if (!map) {
        Toast("Couldn't open " + rel + ": it's damaged, or made by a newer version", ToastKind::Error);
        return false;
    }
    if (std::max(map->paint.width, map->paint.height) > MaxTextureSize()) {
        Toast("This map is larger than this computer's graphics can show", ToastKind::Error);
        return false;
    }
    Editor& e = s.ed;
    e.rel = rel;
    e.path = absolute(rel);
    e.map = std::move(*map);
    e.map.name = fs::u8path(rel).stem().u8string();
    e.battles = battlesOf(e.map);
    e.stamp = dnd::fileStamp(absolute(rel));
    if (vaultStore().ready()) dnd::followNotes(vaultStore().index(), e.map, e.map.note.empty() ? rel : e.map.note);
    if (const double unit = e.map.paint.townUnit; unit != s.pathsOf) { // its streets are as wide as its scale says
        s.pathsOf = unit;
        for (std::size_t i = 0; i < s.nextPaths.size(); ++i) {
            const auto kind = static_cast<dnd::PathKind>(i);
            dnd::MapPath& p = s.nextPaths[i] = dnd::newPath(kind);
            if (unit > 0) p.width = p.widthEnd = dnd::townWidth(kind, unit);
        }
    }
    if (!isCity(s) && s.tool == Tool::Streets) s.tool = Tool::Paths;
    if (!isCity(s) && (s.tool == Tool::Buildings || s.tool == Tool::Lights)) chooseTool(s, Tool::Stamps);
    s.lineKind = -1;
    if (!isCity(s) && s.tool == Tool::Parts) s.tool = Tool::Settings;
    s.checkScale = isCity(s) && e.map.partOf.empty() && !e.map.town.empty();
    s.checkedAt = -10; // the world map may have been changed just now
    s.scaleOffer = 0;
    startPicture(e);
    return true;
}

bool createMap(State& s, const std::string& name, dnd::WorldPaint paint, const dnd::MapScale& scale,
               const std::string& town, double townFeet) {
    dnd::WorldMapFile map;
    const std::string folder = LayoutFolder(paint.townUnit > 0 ? "city-map" : "map", town);
    map.name = freeName(folder, name, {dnd::kWorldMapExtension});
    map.paint = std::move(paint);
    map.scale = scale;
    map.town = town;
    map.townFeet = townFeet;
    const std::string rel = inFolder(folder, map.name + dnd::kWorldMapExtension);
    if (!SaveOrToast(absolute(rel), dnd::serializeWorldMap(map), "the map")) return false;
    s.listDirty = true;
    return openMap(s, rel);
}

int previewLevel(const dnd::WorldPaint& m) { return std::max(m.width, m.height) > 3000 ? 4 : 3; }

bool createPart(State& s, const dnd::PartBox& box, const std::string& name, const std::string& note, int side) {
    Editor& e = s.ed;
    std::random_device random;
    dnd::WorldMapFile map = dnd::cutPart(e.map, box, side, random());
    const std::string folder = folderOf(e.rel);
    map.name = freeName(folder, name, {dnd::kWorldMapExtension});
    map.town = note;
    map.partOf = e.rel;
    map.preview = partPreview(e, box, map.paint);
    const std::string rel = inFolder(folder, map.name + dnd::kWorldMapExtension);
    if (!SaveOrToast(absolute(rel), dnd::serializeWorldMap(map), "the map")) return false;
    e.map.parts.push_back({box.x, box.y, box.w, box.h, rel, note});
    e.part.reset();
    touch(e);
    partsToNote(e);
    s.listDirty = true;
    const std::string of = e.map.name;
    if (!openMap(s, rel)) return false; // saves the city first
    touch(e);                           // saved again with the buildings on its small picture
    Toast(map.name + " is a part of " + of + ". Publish it to open it from the World page", ToastKind::Success);
    return true;
}

void renameMap(State& s, const std::string& rel, const std::string& to) {
    const std::string folder = folderOf(rel);
    const std::string name = freeName(folder, to, {dnd::kWorldMapExtension});
    const std::string target = inFolder(folder, name + dnd::kWorldMapExtension);
    std::error_code ec;
    fs::rename(fs::u8path(absolute(rel)), fs::u8path(absolute(target)), ec);
    if (ec)
        Toast("Couldn't rename the map: " + ec.message(), ToastKind::Error);
    else
        followMap(rel, target);
    s.listDirty = true;
}

void deleteMap(State& s, const Listed& map) {
    const UndoableDelete undo("Deleted " + map.name +
                              (map.image.empty() ? "" : ". Its published picture and note stay"));
    if (!dnd::removeFile(absolute(map.rel))) Toast("Couldn't delete " + map.rel, ToastKind::Error);
    s.listDirty = true;
}

void saveNow(State& s) {
    Editor& e = s.ed;
    if (!e.open()) return;
    if (e.publishing.valid()) { // no more than the picture it's at
        if (e.progress) e.progress->stop = true;
        finishPublish(s);
    }
    if (e.exporting.valid()) finishExport(e);
    for (int tries = 0; tries < 3; ++tries) { // a conflict saves once more, under its new name
        if (e.saving.valid()) finishSave(s);
        if (e.serial == e.savedSerial) return;
        startSave(e);
    }
    if (e.saving.valid()) finishSave(s);
}

void closeMap(State& s) {
    if (!s.ed.open()) return;
    saveNow(s);
    FreeDrawnTexture(s.ed.texture);
    freeStampPictures(s);
    s.ed = Editor{};
    s.listDirty = true;
}

void tickFiles(State& s) {
    Editor& e = s.ed;
    if (!e.open()) return;
    if (e.saving.valid() && e.saving.wait_for(std::chrono::seconds(0)) == std::future_status::ready) finishSave(s);
    if (ready(e.publishing)) finishPublish(s);
    if (ready(e.exporting)) finishExport(e);
    if (e.saving.valid()) return;
    if (e.changedAt >= 0) {
        if (!e.stroke && !e.changing && ImGui::GetTime() - e.changedAt > kSaveAfter) startSave(e);
        return;
    }
    // Nothing of ours to save: a newer file (synced from another computer) is shown.
    if (e.publishing.valid()) return;
    const dnd::FileStamp now = RecentFileStamp(e.path);
    if (now.exists && now != e.stamp && dnd::fileStamp(e.path) == now) {
        const auto bytes = dnd::readFile(e.path);
        e.stamp = now;
        if (auto map = bytes ? dnd::parseWorldMap(*bytes) : std::nullopt) {
            const std::string name = e.map.name;
            e.map = std::move(*map);
            e.map.name = name;
            e.battles = battlesOf(e.map);
            e.undo = {};
            e.chosen.clear();
            e.grab = Editor::Grab::None;
            e.lightsOf = e.light = -1;
            e.changing = false;
            e.label = -1;
            e.labelGrab = Editor::LabelGrab::None;
            startPicture(e);
            Toast("Showing the newer version of " + name + " from the vault", ToastKind::Info);
        }
    }
}

void publish(State& s) {
    Editor& e = s.ed;
    if (e.publishing.valid() || e.map.newer) return;
    const dnd::VaultIndex& index = vaultStore().index();
    if (e.map.image.empty()) {
        const std::string folder = folderOf(e.rel);
        const std::string name = freeName(folder, e.map.name, {".png"});
        e.map.image = inFolder(folder, name + ".png");
        e.map.note = inFolder(folder, freeName(folder, dnd::mapNoteName(e.map.image), {".md"}) + ".md");
    }
    // The note may have been moved, or made by the route window: the one with this map's block.
    const auto text = dnd::readFile(index.absolutePath(e.map.note));
    if (const auto block = text ? dnd::findMapBlock(*text) : std::nullopt; !block || block->map != e.map.image) {
        std::string found;
        for (const auto& note : index.notes()) {
            const auto body = index.text(note.path);
            if (!body || body->find("```dnd-map") == std::string::npos) continue;
            if (const auto places = dnd::findMapBlock(*body); places && places->map == e.map.image) found = note.path;
        }
        if (!found.empty())
            e.map.note = found;
        else if (text) // some other note stands there now
            e.map.note =
                inFolder(folderOf(e.rel), freeName(folderOf(e.rel), dnd::mapNoteName(e.map.image), {".md"}) + ".md");
    }
    // Once there's a picture for players it's kept up to date, also when nothing is hidden any more.
    if (e.map.playersImage.empty() && dnd::anyHidden(e.map.stamps))
        e.map.playersImage = e.map.image.substr(0, e.map.image.rfind('.')) + " (players).png";
    const std::string base = e.map.image.substr(0, e.map.image.rfind('.'));
    for (dnd::LookPicture& l : e.map.looks) { // each has the look in its name
        const dnd::CityLook* look = dnd::cityLook(l.look);
        if (!look) continue;
        const std::string folder = folderOf(base), name = fs::u8path(base).filename().u8string();
        const auto free = [&](const std::string& what) {
            return inFolder(
                folder, freeName(folder, std::string(name).append(" (").append(what).append(")"), {".png"}) + ".png");
        };
        if (l.image.empty()) l.image = free(look->file);
        if (l.players.empty() && !e.map.playersImage.empty()) l.players = free(std::string(look->file) + ", players");
    }
    touch(e); // the names are kept, whatever becomes of it
    e.progress = std::make_shared<PublishProgress>();
    e.progress->all = 1 + static_cast<int>(e.map.looks.size());
    e.publishing =
        writePicture(e, absolute(e.map.image), e.map.playersImage.empty() ? "" : absolute(e.map.playersImage),
                     e.map.looks, e.progress);
}

void exportPicture(State& s, const std::string& file) {
    fs::path path = fs::u8path(file);
    if (dnd::toLower(path.extension().u8string()) != ".png") path += ".png";
    s.ed.exporting = writePicture(s.ed, path.u8string());
}

void setGuide(State& s, const std::string& file) {
    Editor& e = s.ed;
    int w = 0, h = 0;
    std::string rgba;
    if (!LoadImagePixels(file, w, h, rgba) || w <= 0 || h <= 0) {
        Toast("Couldn't open that picture", ToastKind::Error);
        return;
    }
    const std::string ending = dnd::toLower(fs::u8path(file).extension().u8string());
    const std::string name = freeName(folderOf(e.rel), e.map.name + " guide", {ending}) + ending;
    std::error_code ec;
    fs::copy_file(fs::u8path(file), fs::u8path(absolute(inFolder(folderOf(e.rel), name))), ec);
    if (ec) {
        Toast("Couldn't copy the picture into the vault: " + ec.message(), ToastKind::Error);
        return;
    }
    // Fitted to the map, in the middle.
    const double scale =
        std::min(static_cast<double>(e.map.paint.width) / w, static_cast<double>(e.map.paint.height) / h);
    e.map.guide = {
        name, (e.map.paint.width - w * scale) / 2, (e.map.paint.height - h * scale) / 2, w * scale, e.map.guide.opacity,
        true};
    touch(e);
    vaultStore().refreshSoon();
}

namespace {
constexpr const char* kOwnFolder = "Stamps"; // in the vault, for all its worlds
}

void refreshOwnStamps(State& s) {
    const double now = ImGui::GetTime();
    if (now - s.ownChecked < 1) return;
    s.ownChecked = now;
    std::error_code ec;
    const auto time = fs::last_write_time(fs::u8path(absolute(kOwnFolder)), ec).time_since_epoch().count();
    const std::int64_t found = ec ? 0 : time;
    if (found == s.ownTime) return;
    s.ownTime = found;
    s.ownStamps.clear();
    for (fs::directory_iterator it(fs::u8path(absolute(kOwnFolder)), ec), end; !ec && it != end; it.increment(ec))
        if (const std::string file = it->path().filename().u8string();
            dnd::toLower(it->path().extension().u8string()) == ".png" && file.front() != '.')
            s.ownStamps.push_back(dnd::kOwnStamp + file);
    std::sort(s.ownStamps.begin(), s.ownStamps.end(),
              [](const std::string& a, const std::string& b) { return dnd::toLower(a) < dnd::toLower(b); });
    s.pictures->setFolder(absolute(kOwnFolder));
    for (auto it = s.stampTextures.begin(); it != s.stampTextures.end();) {
        if (it->first.rfind(dnd::kOwnStamp, 0) != 0) {
            ++it;
            continue;
        }
        FreeDrawnTexture(it->second.texture);
        it = s.stampTextures.erase(it);
    }
}

void addOwnStamp(State& s, const std::string& file) {
    int w = 0, h = 0;
    std::string rgba;
    if (!LoadImagePixels(file, w, h, rgba) || w <= 0 || h <= 0) {
        Toast("Couldn't open that picture", ToastKind::Error);
        return;
    }
    std::error_code ec;
    fs::create_directories(fs::u8path(absolute(kOwnFolder)), ec);
    std::string base = dnd::safeNoteName(fs::u8path(file).stem().u8string());
    if (base.empty()) base = "Stamp";
    std::string name = base + ".png";
    for (int n = 2; exists(std::string(kOwnFolder) + "/" + name); ++n)
        name = std::string(base).append(" ").append(std::to_string(n)).append(".png");
    fs::copy_file(fs::u8path(file), fs::u8path(absolute(std::string(kOwnFolder) + "/" + name)), ec);
    if (ec) {
        Toast("Couldn't copy the picture into the vault: " + ec.message(), ToastKind::Error);
        return;
    }
    s.ownChecked = -10;
    s.ownTime = -1;
    refreshOwnStamps(s);
    const std::string id = dnd::kOwnStamp + name;
    if (s.scatter)
        s.stampMix.push_back(id);
    else {
        s.stampId = id;
        s.catalog = false;
    }
    used(&dnd::Settings::stampRecent, id);
    s.ed.chosen.clear();
    vaultStore().refreshSoon();
}

} // namespace MyApp::mm

namespace MyApp {

void KeepBattleMapsInMapFile(const std::string& picture, const dnd::MapPlace& place) {
    for (const auto& file : vaultStore().index().mapFiles())
        if (std::any_of(file.links.begin(), file.links.end(), [&](const dnd::FileLink& l) {
                return l.kind == dnd::LinkKind::OwnFile && l.target == picture;
            })) {
            const std::string rel = file.path;
            mm::changeMap(mm::state(), rel, [&](dnd::WorldMapFile& map) {
                const int which = dnd::buildingOfPlace(map.stamps, place);
                if (which < 0 || map.stamps[static_cast<std::size_t>(which)].battles == place.battles) return false;
                map.stamps[static_cast<std::size_t>(which)].battles = place.battles;
                return true;
            });
            return;
        }
}

void FollowBattleMapRename(const std::string& from, const std::string& to) {
    if (!vaultStore().ready()) return;
    const dnd::VaultIndex& index = vaultStore().index();
    const auto edit = [&](const dnd::FileLink& l) {
        return l.kind == dnd::LinkKind::BattleMap && l.target == from ? to : l.target;
    };
    for (const auto& note : index.notes()) {
        const auto has = [&](const dnd::FileLink& l) { return l.kind == dnd::LinkKind::BattleMap && l.target == from; };
        if (std::none_of(note.blockLinks.begin(), note.blockLinks.end(), has)) continue;
        const std::string path = index.absolutePath(note.path);
        if (const auto text = dnd::readFile(path)) SaveOrToast(path, dnd::editNoteLinks(*text, edit), "a map's note");
    }
    std::vector<std::string> files;
    for (const auto& file : index.mapFiles())
        if (std::any_of(file.links.begin(), file.links.end(), [&](const auto& l) { return l.target == from; }) ||
            (mm::state().ed.open() && mm::state().ed.rel == file.path))
            files.push_back(file.path);
    for (const auto& rel : files)
        mm::changeMap(mm::state(), rel, [&](dnd::WorldMapFile& map) {
            bool any = false;
            const auto follow = [&](std::vector<std::string>& battles) {
                for (auto& b : battles)
                    if (b == from) b = to, any = true;
            };
            for (auto& m : map.stamps) follow(m.battles);
            for (auto& p : map.placed) follow(p.battles);
            return any;
        });
    vaultStore().refreshSoon();
}

} // namespace MyApp
