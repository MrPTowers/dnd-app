#pragma once

// Improved note templates for every typed note (#522): God, Group, Nation, Landmass, Region, Settlement,
// Creature, Field, Technology and Session. NPC and PC have their own (improveCharacterTemplate, #81).
//
// An improved template has queryable properties, a Quick reference callout under the title, "##" section
// headings, no leftover placeholders ("Nation name", ">Description of the flora", empty [[]] items) and the
// type's sections. The vault template's own sections and scaffolds are kept.

#include <string>
#include <utility>
#include <vector>

namespace dnd {

class VaultIndex;
struct VaultNote;

struct TemplateSection {
    int level = 2;
    std::string heading;
    std::vector<std::string> aliases; // other headings that mean this section ("Groups" for "Members")
};

struct NoteTemplateType {
    std::string type;                                            // "God": the template is "Template, God"
    std::vector<std::string> tags;                               // the first is the type's own tag
    std::vector<std::pair<std::string, std::string>> properties; // key, default
    std::string callout;       // the callout under the title, one "> " line each, "\n" ended
    std::string calloutMarker; // a callout already there when the body holds this ("[!summary]")
    std::vector<TemplateSection> sections;
    std::vector<std::string> placeholders; // template lines dropped (trimmed, case ignored)
    std::vector<std::string> dropped;      // headings dropped when nothing but placeholders is under them
};

const std::vector<NoteTemplateType>& noteTemplateTypes();
// By type ("Technology", "Template, Technology") or tag ("technology"; "invention-lore" is not a type's own tag).
const NoteTemplateType* noteTemplateType(const std::string& typeOrTag);

// The improved version of a vault template of `type`. A template already marked "dnd-toolbox-template" comes back
// unchanged, so improving twice changes nothing.
std::string improveNoteTemplate(const NoteTemplateType& type, const std::string& templateText);

// The same reshaping for a note of that type (#525): properties, tags, callout, headings and sections, the
// note's own text kept, no marker.
std::string restructureNote(const NoteTemplateType& type, const std::string& noteText);

// Properties of a note that the vault answers clearly (#525), for the ones still empty: a Region's or Nation's
// landmass from the landmass folder it sits in, a Settlement's nation from its nation's folder, a Building's or
// District's settlement and a Landmark's or Natural feature's region, nation and landmass likewise, a Group's nation
// from the first nation linked under Locations, a Technology's field from the first field it links (as links,
// "[[Tegenmar]]"), and a session note's date from its name when the date is empty or template text ("{{date}}").
// Nothing is guessed beyond that.
std::vector<std::pair<std::string, std::string>> clearPropertyFills(const VaultIndex& vault, const VaultNote& note,
                                                                    const NoteTemplateType& type,
                                                                    const std::string& noteText);

} // namespace dnd
