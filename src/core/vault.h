#pragma once

// Index of an Obsidian vault: every markdown note with its title, folder, tags, aliases,
// [[links]] and ![[embeds]]; link resolution the way Obsidian does it; backlinks; full-text
// search; and incremental refresh so changes made in Obsidian (or synced by Obsidian Sync)
// show up without restarting.

#include "core/link_text.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/worlds.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace dnd {

// A [[wikilink]] / ![[embed]] found in a note.
struct WikiLink {
    std::string target;  // "Medire Thorne" or "Places/Annabar" (no .md)
    std::string heading; // after '#', if any
    std::string alias;   // after '|', if any
    bool embed = false;  // ![[...]]
};

// Parses every [[...]] / ![[...]] in markdown text (ignoring fenced code blocks).
std::vector<WikiLink> parseWikiLinks(const std::string& markdown);

struct VaultNote {
    std::string path;              // relative to the vault, '/' separators, e.g. "Sagar/Characters/NPCs/Medire.md"
    std::string title;             // file name without .md
    std::string folder;            // relative folder ("" for the vault root)
    std::vector<std::string> tags; // the tags property's tags first, then #tags from the text
    int propertyTags = 0;          // how many of `tags` came from the tags property (#526)
    std::vector<std::string> aliases;
    std::vector<WikiLink> links;
    std::vector<FileLink> blockLinks; // of its dnd-map, dnd-route and leaflet blocks
    std::string id;                   // its permanent ID (link_text.h), "" while it has none
    FileStamp stamp;
};

// A map maker's file and what it links to.
struct VaultMapFile {
    std::string path;
    std::vector<FileLink> links;
    FileStamp stamp;
};

// A note the Tables page reads tables from: tagged as one, or in a folder for them.
bool isTableNote(const VaultNote& note);

// True if `path` contains a .obsidian folder.
bool isObsidianVaultPath(const std::string& path);

class VaultIndex {
public:
    // Scans the whole vault. Returns false if it isn't a readable folder.
    bool open(const std::string& root);
    void close();
    bool isOpen() const { return !root_.empty(); }
    const std::string& root() const { return root_; }

    // Re-checks every file's stamp; re-reads changed notes, adds new ones, drops deleted
    // ones. Returns true if anything changed. Cheap enough to call every couple of seconds.
    bool refresh();
    int generation() const { return generation_; } // bumped on every change

    const std::vector<VaultNote>& notes() const { return notes_; }
    const VaultNote* find(const std::string& path) const;
    std::string absolutePath(const std::string& relativePath) const;

    // Current text of a note (from the cache, reloaded when the file changes).
    std::optional<std::string> text(const std::string& path) const;
    // Replaces a known note's cached text (the app just wrote it, #453); false when the note isn't indexed.
    bool setText(const std::string& path, const std::string& text);
    // The vault-relative path of an absolute one inside the vault ("" when outside).
    std::string relativePath(const std::string& absolute) const;

    // Resolves a link target like Obsidian: exact relative path first, then a note whose
    // title (or alias) matches, preferring the one closest to `fromPath`. Case-insensitive.
    const VaultNote* resolve(const std::string& target, const std::string& fromPath = "") const;

    // The note with this ID. When several have it (a note copied outside the app), the one with this title or path.
    const VaultNote* withId(const std::string& id, const std::string& name = "") const;
    // The note a link leads to: by its ID when it has one, and by its name.
    const VaultNote* follow(const FileLink& link, const std::string& fromPath = "") const;
    // How a link names this note: its title, or its path (without .md) when another has the same title.
    std::string linkName(const VaultNote& note) const;

    // Non-note files (images, PDFs) for ![[image.png]] embeds: relative path or "".
    std::string resolveAttachment(const std::string& target, const std::string& fromPath = "") const;

    // This index as it will be once these files have moved (old path -> new path), without touching any: to see where
    // links would lead then.
    VaultIndex afterMoving(const std::map<std::string, std::string>& moved) const;

    // Notes that link to `path`, in their text or as a place on a map.
    std::vector<const VaultNote*> backlinks(const std::string& path) const;

    // Notes with a tag (exact, or a parent of a nested tag: "dnd" matches "dnd/session").
    std::vector<const VaultNote*> withTag(const std::string& tag) const;

    struct SearchHit {
        const VaultNote* note;
        int score;
        std::string snippet; // line around the first body match ("" for title-only matches)
    };
    // Title/alias matches rank first, then tag and body matches. Empty query -> nothing.
    std::vector<SearchHit> search(const std::string& query, std::size_t limit = 50) const;

    // All folders that contain notes (sorted), for the browser tree.
    std::vector<std::string> folders() const;

    // Relative paths of every non-note file (images, PDFs...).
    const std::vector<std::string>& attachments() const { return attachments_; }
    // The map maker's files, by path.
    const std::vector<VaultMapFile>& mapFiles() const { return mapFiles_; }
    const VaultMapFile* mapFile(const std::string& path) const; // case ignored

private:
    void reindex(); // rebuilds the lookups below after notes_ changed

    std::string root_;
    std::vector<VaultNote> notes_;
    // Lookups into notes_ (#463): by path, and by lower-case title and alias (indices in notes_ order).
    std::unordered_map<std::string, std::size_t> byPath_;
    std::unordered_map<std::string, std::vector<std::size_t>> byTitle_, byAlias_, byId_;
    // Who links to each note (indices in notes_), built on first use after a change (#463).
    mutable std::vector<std::vector<std::size_t>> backlinks_;
    mutable bool backlinksBuilt_ = false;
    // path -> text and its lower-case copy (for search). Shared and never changed in place (#463): copying the
    // index for a refresh scan copies pointers, not the vault's text.
    struct NoteText {
        std::string text, lowered;
    };
    std::map<std::string, std::shared_ptr<const NoteText>> texts_;
    std::vector<std::string> lowerPaths_, lowerTitles_; // by notes_ index, for resolve()
    std::vector<std::string> attachments_;              // relative paths of non-markdown files
    std::vector<VaultMapFile> mapFiles_;
    int generation_ = 0;
};

// Templates and folders that go together (#451), matched by the template's first tag ("Template, Settlement" is
// tagged settlement): the template for notes in a folder (the tag most of its notes carry) and the folder that
// holds the most notes with a template's tag. "" when nothing fits.
std::string templateForFolder(const VaultIndex& vault, const std::string& folder);
// With several worlds (#528), only this one's folders and the ones outside every world count.
std::string folderForTemplate(const VaultIndex& vault, const std::string& templatePath, const WorldScope& scope = {});

} // namespace dnd
