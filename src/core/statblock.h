#pragma once

// Monster stat blocks in the Fantasy Statblocks plugin's format (```statblock YAML), and
// the note templates used when the app creates notes.

#include "core/vault.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

struct Statblock {
    std::string name;
    int armorClass = 10;
    int hitPoints = 1;
    std::string hitDice;        // "6d10 + 12", if given
    int initiativeModifier = 0; // "modifier", else from DEX
    std::array<int, 6> stats{10, 10, 10, 10, 10, 10};
    std::string challenge; // "cr"
    std::string sizeType;  // "Medium humanoid"
    std::string alignment, speed, senses, languages;
    std::string resistances, immunities, vulnerabilities, conditionImmunities;
    // name + description, from the traits / actions / bonus_actions / reactions / legendary_actions lists
    using Features = std::vector<std::pair<std::string, std::string>>;
    Features traits, actions, bonusActions, reactions, legendary;
};

// Parses the YAML inside a ```statblock block. nullopt if it has no name.
std::optional<Statblock> parseStatblock(const std::string& yaml);

// Writes a ```statblock block (with the usual Fantasy Statblocks keys).
std::string statblockBlock(const Statblock& s);

struct VaultStatblock {
    std::string notePath;
    Statblock statblock;
};

// Every ```statblock block in the vault.
std::vector<VaultStatblock> findStatblocks(const VaultIndex& vault);

// A vault statblock as a bestiary monster (source kVaultSource), for the encounter tracker,
// the Reference and the World page.
struct Monster;
Monster monsterFromStatblock(const Statblock& s);

// Fills the Templater expressions DnD Toolbox understands (<% tp.file.title %>,
// <% tp.date.now(...) %>) and removes other <% ... %> blocks, which Templater won't run on
// files created outside Obsidian.
std::string applyTemplate(std::string text, const std::string& title, const std::string& date);

// Improved NPC / PC note templates: adds queryable properties (race, location, faction,
// status, campaign, first-seen, ...), a quick-reference callout under the title, and moves
// the empty "Race:/Age:/Gender:" (and for PCs "Player:/Class:") body lines into those
// properties. Everything else in the template is kept. Marked with
// "dnd-toolbox-template: 1" so improving twice changes nothing.
std::string improveCharacterTemplate(const std::string& templateText, bool playerCharacter);
bool isImprovedTemplate(const std::string& templateText);

// The folder most notes with `tag` live under (their deepest common folder covering at
// least half of them), e.g. "Sagar/Characters/NPCs" for "npc". "" if no notes have the tag.
std::string folderForTag(const VaultIndex& vault, const std::string& tag);

} // namespace dnd
