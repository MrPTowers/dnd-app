#include "core/building_maps.h"

#include "core/map_labels.h"
#include "core/map_names.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace dnd {

namespace {

std::string folderIn(const std::string& campaignFolder) {
    return (campaignFolder.empty() ? "" : campaignFolder + "/") + "DnD Toolbox/Battle maps/";
}
constexpr const char* kEnding = ".json";

bool isOf(const std::string& file, const std::string& campaignFolder) {
    const std::string folder = folderIn(campaignFolder);
    return file.rfind(folder, 0) == 0 && file.find('/', folder.size()) == std::string::npos;
}

// How far a building is from a place that could be its own; negative when it can't be.
double farFrom(const MapStamp& s, const MapPlace& p) {
    if (!s.building()) return -1;
    const StampBox box = solidBox(s);
    const double far = std::hypot(box.midX() - p.at.x, box.midY() - p.at.y);
    if (far < 1) return far; // the building may have another name since
    std::string name = buildingName(s);
    std::replace(name.begin(), name.end(), '|', '/');
    return (p.note.empty() ? s.note.empty() && name == p.name : s.note == p.note) ? far : -1;
}

template <class List, class Far>
int nearest(const List& list, const Far& far) {
    int best = -1;
    double least = 0;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (const double d = far(list[i]); d >= 0 && (best < 0 || d < least)) best = static_cast<int>(i), least = d;
    return best;
}

} // namespace

std::string battleMapFile(const std::string& campaignFolder, const std::string& name) {
    return folderIn(campaignFolder) + name + kEnding;
}

std::string battleMapOf(const std::vector<std::string>& files, const std::string& campaignFolder) {
    for (const auto& f : files)
        if (isOf(f, campaignFolder)) {
            const std::string name = f.substr(f.rfind('/') + 1);
            return name.substr(0, name.rfind('.'));
        }
    return "";
}

void pickBattleMap(std::vector<std::string>& files, const std::string& campaignFolder, const std::string& name) {
    files.erase(std::remove_if(files.begin(), files.end(), [&](const auto& f) { return isOf(f, campaignFolder); }),
                files.end());
    if (!name.empty()) files.push_back(battleMapFile(campaignFolder, name));
    std::sort(files.begin(), files.end());
}

int buildingOfPlace(const std::vector<MapStamp>& all, const MapPlace& place) {
    return nearest(all, [&](const MapStamp& s) { return farFrom(s, place); });
}

int placeOfBuilding(const std::vector<MapPlace>& places, const MapStamp& building) {
    return nearest(places, [&](const MapPlace& p) { return farFrom(building, p); });
}

bool battleMapsToPlaces(const std::vector<MapStamp>& all, std::vector<MapPlace>& places, int* missing) {
    bool changed = false;
    if (missing) *missing = 0;
    for (const MapStamp& s : all) {
        if (!s.building()) continue;
        const int at = placeOfBuilding(places, s);
        if (at < 0) {
            if (missing && !s.battles.empty()) ++*missing;
            continue;
        }
        MapPlace& p = places[static_cast<std::size_t>(at)];
        // Another building may be the one it stands for: the nearest.
        if (const int own = buildingOfPlace(all, p); own < 0 || &all[static_cast<std::size_t>(own)] != &s) continue;
        if (p.battles == s.battles) continue;
        p.battles = s.battles;
        changed = true;
    }
    return changed;
}

} // namespace dnd
