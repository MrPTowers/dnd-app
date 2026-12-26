#pragma once

// Settlement notes in the vault (#452): notes tagged settlement (type, nation, region, population), the shop size
// each one sets, and the NPCs who live there (their `location` links it).

#include "core/shop.h"
#include "core/vault.h"

#include <string>
#include <vector>

namespace dnd {

struct SettlementInfo {
    std::string path, title;
    std::string type;           // "city", "village", ... as written
    std::string nation, region; // link targets or text, "" when unset
    long long population = -1;  // -1 when unset or unreadable
};

// Every settlement note (not in a Templates folder), by title.
std::vector<SettlementInfo> vaultSettlements(const VaultIndex& vault);
const SettlementInfo* findSettlement(const std::vector<SettlementInfo>& list, const std::string& pathOrTitle);

// "9,000", "~9000", "9k", "about 12 000" -> the number; -1 when there's none.
long long parsePopulation(const std::string& text);
// The shop size a settlement sets: its type word (hamlet/village, town, city, metropolis/capital) when it has one,
// otherwise its population (under 1,000 village, under 6,000 town, under 25,000 city), otherwise Town.
Settlement settlementSize(const SettlementInfo& s);
std::string withCommas(long long n); // "9,000"
// "City · pop. 9,000 · Queendom of Adria" (only the parts that are set).
std::string settlementSummary(const SettlementInfo& s);

// NPC notes (tagged npc) whose `location` links the settlement, by title.
std::vector<const VaultNote*> settlementPeople(const VaultIndex& vault, const std::string& settlementPath);

} // namespace dnd
