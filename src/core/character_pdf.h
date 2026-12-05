#pragma once

// A character as a printable PDF sheet: the header and combat numbers, abilities, saves and skills,
// attacks, proficiencies, features, spells, inventory and notes. The DM's private notes are left out.

#include "core/character.h"

#include <string>

namespace dnd {

std::string characterSheetPdf(const Character& c);

} // namespace dnd
