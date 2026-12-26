#pragma once

// Permanent IDs for a world's notes (core/note_ids.h).

#include "core/note_ids.h"

#include <string>

namespace MyApp {

// Call every frame: keeps track of where the notes are, gives notes made since their IDs, and offers the window once to
// a world whose notes don't have them.
void NoteIdsTick();
void DrawNoteIdsWindow();
void OpenNoteIdsWindow();
bool WorldHasNoteIds();                   // the open campaign's world
const dnd::KnownNotes& KnownVaultNotes(); // where this computer last saw each note
// Of several notes with this ID, this one keeps it; the others get a new one.
void KeepNoteId(const std::string& id, const std::string& path);

} // namespace MyApp
