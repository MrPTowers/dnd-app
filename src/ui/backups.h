#pragma once

// Backups while the app runs (#227): keeps a version of what each save replaces, takes the daily snapshot and tidies
// up, all on its own thread. The store is core/backups.h; the Settings card and the window are in backups_window.cpp.

#include "core/backups.h"

#include <string>

namespace MyApp {

void BackupsTick(); // every frame, by the shell
void StopBackups(); // at exit: finishes what's waiting

dnd::BackupStore& backupStore();
std::string BackupDir();                     // where the backups are, or should be
std::string BackupProblem();                 // why they aren't working ("" = they are)
bool BackupBusy();                           // a snapshot or a move is running
void TakeSnapshotNow();                      // "Back up now"
void MoveBackups(const std::string& folder); // "" = back to the settings folder
void PruneBackups();                         // after the limit changed

// Keeps a file's content right now, before a change that needs it to be safe. Its name in the backups, or "" (with
// `error`) when it couldn't be kept. Any thread.
// `vault`: the one the file is in, when that isn't the connected one yet.
std::string BackupNow(const std::string& path, const std::string& data, const std::string& why,
                      std::string* error = nullptr, const std::string& vault = "");
std::vector<dnd::BackupSource> BackupSourcesNow();

// Settings > Backups (backups_window.cpp).
void DrawBackupSettings();
void ShowBackups(const std::string& what = ""); // "file" opens it by file
void DrawBackupsWindow();                       // every frame, by the shell

} // namespace MyApp
