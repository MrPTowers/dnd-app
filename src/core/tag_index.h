#pragma once

// Tags.md (#526): a note at the vault root that lists every tag and what it means. Each tag is a "### tag" heading
// under "## Note types" (tags with a template), "## Other tags" or "## DnD Toolbox tags" (the app's own
// dnd-toolbox/...), with its meaning, its template, how many notes carry it and a folded Obsidian search listing
// them. The meanings are the user's: the app only refreshes the rest, and adds new tags when asked.

#include <map>
#include <string>
#include <vector>

namespace dnd {

class VaultIndex;

inline constexpr const char* kTagIndexPath = "Tags.md";

struct VaultTags {
    std::map<std::string, int> counts;            // lowercase tag -> notes carrying it in their tags property
    std::map<std::string, std::string> spelling;  // lowercase tag -> as first written ("HUB")
    std::map<std::string, std::string> templates; // lowercase tag -> its template's title ("Template, God")
};

// Every tag in the vault's tags properties (#tags in the text are left out), not counting Templates, Tags.md or
// the app's backups; and the templates whose first tag names a type.
VaultTags collectVaultTags(const VaultIndex& vault);

// The meaning DnD Toolbox suggests for a tag it knows, else "".
std::string defaultTagMeaning(const std::string& tag);

// Tags.md written from `existing` (its meanings and the text above the first "##" kept): every tag already in it
// (unused ones kept, with 0 notes), plus, when `addNew`, the vault's tags it doesn't have yet with a suggested
// meaning; a template's type tag counts even with no notes yet. `existing` empty: a new index with every tag.
std::string tagIndexText(const std::string& existing, const VaultTags& tags, bool addNew);

// The vault's tags (and templates' type tags) that `existing` doesn't list yet, as spelled in the notes.
std::vector<std::string> tagsMissingFromIndex(const std::string& existing, const VaultTags& tags);

} // namespace dnd
