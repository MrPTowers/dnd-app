#pragma once

// Session notes in the vault's own format:
//
//   ---
//   date: 2026-04-26
//   group: HP
//   session: 15
//   tags:
//     - dnd/session
//   ---
//
//   > [!abstract] Navigation
//   > **Previous:** [[2026-04-19]]
//   > **Next:** N/A
//
//   ## Live Notes
//
// Notes are recognised by the "dnd/session" tag; "group" ties them to a campaign.

#include "core/vault.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kSessionTag = "dnd/session";
inline constexpr const char* kToolboxHeading = "## DnD Toolbox";

struct SessionNote {
    std::string path;  // relative to the vault
    std::string title; // file name without .md, usually the date
    std::string date;  // "date" property
    std::string group; // "group" property
    int number = 0;    // "session" property
};

// Session notes of one group (all groups if `group` is empty), oldest first (by session
// number, then date).
std::vector<SessionNote> listSessions(const VaultIndex& vault, const std::string& group);

// Most common group among session notes in the vault ("" if none).
std::string guessSessionGroup(const VaultIndex& vault);

// Folder holding most session notes, or "Session notes" if there are none yet.
std::string sessionFolder(const VaultIndex& vault);
// Where a campaign's new session notes go (#466): the folder inside `campaignFolder` holding most of its session
// notes, else "<campaignFolder>/Sessions" (never a folder outside the campaign). sessionFolder() when no campaign.
std::string sessionFolderFor(const VaultIndex& vault, const std::string& campaignFolder);

// Replaces the "**Next:** ..." navigation line with a link to `nextTitle`. Unchanged text if
// there is no such line.
std::string setNextLink(const std::string& noteText, const std::string& nextTitle);

// Appends `lines` (markdown) under the "## DnD Toolbox" heading, creating the heading at the
// end of the note if needed. A `title` becomes a "### title" sub-heading.
std::string appendToToolboxSection(const std::string& noteText, const std::string& title,
                                   const std::vector<std::string>& lines);

struct CreatedSession {
    SessionNote note;
    bool updatedPrevious = false;
};

// Creates "<sessionFolder>/<date>.md" as the next session of `group` and links it from the
// previous one. Fails if a note for that date already exists.
// `folder` overrides the usual session folder (e.g. "<campaign>/Sessions"). The vault's session template
// ("Template, Session" in a Templates folder) is used when there is one (#451).
std::optional<CreatedSession> createSessionNote(const VaultIndex& vault, const std::string& date,
                                                const std::string& group, std::string* error = nullptr,
                                                const std::string& folder = "");

// A new session note's text from a template (#451): Templater fields filled, date / group / session set, the
// session tag added, and the navigation callout's Previous filled (added when the template has none).
std::string sessionNoteFromTemplate(const std::string& templateText, const std::string& date, const std::string& group,
                                    int number, const std::string& previousTitle);
// The text of "Template, <type>.md" in the vault's Templates folders, if there is one.
std::optional<std::string> vaultTemplate(const VaultIndex& vault, const std::string& type);

} // namespace dnd
