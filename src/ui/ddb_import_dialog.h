#pragma once

// "Import from D&D Beyond": a public character's link or a saved JSON file becomes a character in
// the open campaign.

namespace MyApp {

void OpenDdbImport();
void DrawDdbImportDialog(); // every frame while the Campaign page is shown

} // namespace MyApp
