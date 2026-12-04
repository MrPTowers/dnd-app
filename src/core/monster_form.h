#pragma once

// The workshop's monster form: a 5etools monster as stat block fields (feature text keeps its
// 5etools tags), and back. Fields left as they were keep their original 5etools data exactly.

#include "core/bestiary.h"
#include "core/statblock.h"

#include <nlohmann/json.hpp>

#include <optional>

namespace dnd {

// The form for a monster (feature text joins its paragraphs, tags kept).
Statblock monsterForm(const Monster& m);
// The form for a raw 5etools monster (nullopt when it can't be read, e.g. a _copy of a missing monster).
std::optional<Statblock> monsterFormFromJson(const nlohmann::json& raw);

// `raw` with the fields that differ between `before` and `after` written from `after`. A raw
// without a name (a new monster) gets every field.
nlohmann::json monsterJsonFromForm(const nlohmann::json& raw, const Statblock& before, const Statblock& after);

// "Medium humanoid (elf)" -> size ["M"], type {"type": "humanoid", "tags": ["elf"]}.
void writeSizeType(nlohmann::json& out, const std::string& text);
// "lawful good" -> ["L", "G"]; anything else -> [{"special": text}].
nlohmann::json alignmentJson(const std::string& text);
// "30 ft., fly 60 ft. (hover)" -> {"walk": 30, "fly": 60, "canHover": true}.
nlohmann::json speedJson(const std::string& text);

} // namespace dnd
