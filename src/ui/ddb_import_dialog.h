#pragma once

// "Import from D&D Beyond": a public character's link or a saved JSON file becomes a character in
// the open campaign.

#include "core/character.h"

#include <optional>
#include <string>

namespace MyApp {

void OpenDdbImport();
void DrawDdbImportDialog(); // every frame while the Campaign page is shown

// Reimporting a character from its saved D&D Beyond id (#300): the download runs in the background; the
// Characters page takes the result and merges it (dnd::reimportedFromDdb).
struct DdbReimport {
    std::string name;                    // the character in the app
    std::optional<dnd::Character> fresh; // the D&D Beyond sheet, or nullopt with `error`
    std::string error;
};
void StartDdbReimport(const std::string& name, const std::string& ddbId);
bool DdbReimportBusy();
std::optional<DdbReimport> TakeDdbReimport();

} // namespace MyApp
