#pragma once

// The vault health check (#450): typed notes that don't match their template, missing tags, broken links,
// notes with the same name and template text left in a note. The safe fixes (missing properties, empty
// missing sections, a missing tag) are done by fixNoteHealth; the rest are only listed.

#include "core/vault.h"

#include <string>
#include <vector>

namespace dnd {

enum class HealthKind { Template, MissingTag, BrokenLink, SameName, TemplateText, TagIndex };
inline constexpr int kHealthKindCount = 6;

struct HealthIssue {
    HealthKind kind = HealthKind::Template;
    std::string path;                 // the note
    std::string templatePath;         // Template / MissingTag: the template it should match
    std::vector<std::string> missing; // Template: "property: x" / "section: x"; BrokenLink: the targets;
                                      // TagIndex: the tags Tags.md doesn't list yet
    std::vector<std::string> others;  // SameName: the other notes' paths
    std::string tag;                  // MissingTag: the tag to add
    bool fixable() const {
        return kind == HealthKind::Template || kind == HealthKind::MissingTag || kind == HealthKind::TagIndex;
    }
};

// Everything the check finds, by note path within each kind. Notes in Templates folders and in the app's own
// data folders ("DnD Toolbox") are left out.
std::vector<HealthIssue> checkVaultHealth(const VaultIndex& vault);

// The note's text with the template's missing properties (empty), missing "## " sections (empty, at the end, in
// the template's order) and `tag` (when not empty) added. Nothing else changes.
std::string fixNoteHealth(const std::string& noteText, const std::string& templateText, const std::string& tag);

// "Notes that don't match their template", ... for headings.
const char* healthKindName(HealthKind kind);

} // namespace dnd
