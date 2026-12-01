#pragma once

// Markdown notes with YAML frontmatter, as used by Obsidian.
//
// Supports the subset of YAML that Obsidian properties use (text, numbers, booleans,
// dates, and lists in block or [flow] style). Anything else (nested maps, multi-line
// strings, comments) is kept verbatim. Properties the app doesn't change are written back
// exactly as they were read, so editing one property doesn't reformat a user's note.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct NoteProperty {
    enum class Kind { Scalar, List, Raw };

    std::string key; // empty for raw lines that aren't key/value pairs (e.g. comments)
    Kind kind = Kind::Scalar;
    std::string value;              // Scalar: unquoted text
    std::vector<std::string> items; // List: unquoted items
    std::vector<std::string> lines; // original source lines (written back if unmodified)
    bool modified = false;
};

class Note {
public:
    static Note parse(const std::string& text);
    std::string serialize() const;

    bool hasFrontmatter() const { return hasFrontmatter_; }
    const std::vector<NoteProperty>& properties() const { return properties_; }

    bool has(const std::string& key) const;
    // Scalar value (or the first list item), if present.
    std::optional<std::string> get(const std::string& key) const;
    std::string get(const std::string& key, const std::string& fallback) const;
    int getInt(const std::string& key, int fallback) const;
    // List items (a scalar becomes a one-item list).
    std::vector<std::string> getList(const std::string& key) const;

    void set(const std::string& key, const std::string& value);
    void set(const std::string& key, int value) { set(key, std::to_string(value)); }
    void setList(const std::string& key, const std::vector<std::string>& items);
    void remove(const std::string& key);

    // Tags from the "tags" property, without a leading '#'.
    std::vector<std::string> tags() const;

    std::string body;

private:
    NoteProperty* find(const std::string& key);
    const NoteProperty* find(const std::string& key) const;

    std::vector<NoteProperty> properties_;
    bool hasFrontmatter_ = false;
    bool crlf_ = false;                                  // file used Windows line endings
    std::string openFence_ = "---", closeFence_ = "---"; // kept as written (may have trailing spaces)
};

// ---- App-owned notes ------------------------------------------------------------------------

// Frontmatter keys identifying notes written by DnD Toolbox.
inline constexpr const char* kNoteTypeKey = "dnd-toolbox";
inline constexpr const char* kNoteVersionKey = "dnd-toolbox-version";
inline constexpr int kNoteFormatVersion = 1;

// Version of an app-owned note (0 if it has none).
int noteFormatVersion(const Note& note);

// Brings an app-owned note up to kNoteFormatVersion. Returns true if anything changed.
bool migrateNote(Note& note);

// Quotes a YAML scalar if needed so it reads back unchanged.
std::string yamlScalar(const std::string& value);

} // namespace dnd
