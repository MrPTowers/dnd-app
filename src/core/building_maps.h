#pragma once

// The battle map of a building on a city map (#264). City maps belong to a world and battle maps to a campaign, so a
// building keeps one for each campaign, as the battle map's own file. The same list is with the building in the map
// maker's file and with its place in the published map's note; a change on one is taken over by the other.

#include "core/map_route.h"
#include "core/map_stamps.h"

#include <string>
#include <vector>

namespace dnd {

// "World/Campaigns/The Drowned Bell/DnD Toolbox/Battle maps/Inn.json"
std::string battleMapFile(const std::string& campaignFolder, const std::string& name);
// The name of this campaign's one, "" for none.
std::string battleMapOf(const std::vector<std::string>& files, const std::string& campaignFolder);
void pickBattleMap(std::vector<std::string>& files, const std::string& campaignFolder, const std::string& name);

// The building a published place stands for, or -1; and the place of a building.
int buildingOfPlace(const std::vector<MapStamp>& all, const MapPlace& place);
int placeOfBuilding(const std::vector<MapPlace>& places, const MapStamp& building);
// The buildings' battle maps in a note's places. False when they all were there; `missing` counts the buildings with
// one that have no place yet.
bool battleMapsToPlaces(const std::vector<MapStamp>& all, std::vector<MapPlace>& places, int* missing = nullptr);

} // namespace dnd
