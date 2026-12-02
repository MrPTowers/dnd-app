#pragma once

// NPC generator: name, ancestry and gender (from the name tables) plus occupation,
// appearance, personality, motivation, mannerism, voice and quirk from NPC tables.
// Bundled tables live in assets/data/npc.txt; a vault note can add entries.

#include "core/names.h"
#include "core/rng.h"

#include <array>
#include <istream>
#include <map>
#include <string>
#include <vector>

namespace dnd {

enum class NpcField { Name, Ancestry, Gender, Occupation, Appearance, Trait, Motivation, Mannerism, Voice, Quirk };
inline constexpr std::size_t kNpcFieldCount = 10;

// Display label ("Personality" for Trait) and table key ("trait").
const char* npcFieldLabel(NpcField field);
const char* npcFieldKey(NpcField field);

struct NpcTables {
    std::map<std::string, std::vector<std::string>> lists; // key ("occupation") -> entries

    void merge(const NpcTables& other); // appends entries that aren't there yet
};

// "[occupation]\nBlacksmith | Commoner\n..." (see assets/data/npc.txt).
NpcTables parseNpcTables(std::istream& in);
NpcTables loadNpcTables(const std::string& path);
// A vault note: "## Occupation" (or Appearance, Personality/Trait, ...) headings followed
// by "- entry" bullets.
NpcTables parseNpcNote(const std::string& markdown);
// Starter text for that note.
std::string npcNoteTemplate();

struct Npc {
    std::array<std::string, kNpcFieldCount> fields;
    std::string statblock; // suggested 5etools monster name ("Guard"), from the occupation

    const std::string& get(NpcField f) const { return fields[static_cast<std::size_t>(f)]; }
    std::string& get(NpcField f) { return fields[static_cast<std::size_t>(f)]; }
};

struct NpcOptions {
    std::string ancestry; // race ("Elf"), "" = any
    std::string variant;  // "Drow", "" = any variant of the race
    NameGender gender = NameGender::Any;
};

// Generates an NPC. Fields marked in `locked` are copied from `previous`.
Npc generateNpc(const NpcTables& tables, const std::vector<NameTable>& names, const NpcOptions& options, Rng& rng,
                const Npc* previous = nullptr, const std::array<bool, kNpcFieldCount>& locked = {});

// Rerolls one field (keeping name/ancestry/gender consistent where needed).
void rerollNpcField(Npc& npc, NpcField field, const NpcTables& tables, const std::vector<NameTable>& names,
                    const NpcOptions& options, Rng& rng);

// Markdown lines describing the NPC (for notes and copying).
std::vector<std::string> npcSummaryLines(const Npc& npc);

} // namespace dnd
