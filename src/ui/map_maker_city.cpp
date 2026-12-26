// The towns of a world map and their city maps (#263): a town's city map is the one that names its note, or one picked
// by hand. It's opened from here, or started.

#include "core/text.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <string>
#include <vector>

namespace MyApp::mm {

namespace {

// The one that's found by the note: the choice made on a Leaflet marker, or the city map that names it.
const Listed* byNote(const std::vector<const Listed*>& maps, const std::string& note) {
    const auto& index = vaultStore().index();
    std::string picked;
    if (const auto* town = noteCalled(state(), note))
        if (const auto text = index.text(town->path)) picked = dnd::pickedCityMap(*text);
    const auto find = [&](const auto& test) {
        const auto it = std::find_if(maps.begin(), maps.end(), [&](const Listed* l) { return test(*l); });
        return it == maps.end() ? nullptr : *it;
    };
    if (!picked.empty())
        if (const Listed* l = find([&](const Listed& m) { return m.image == picked; })) return l;
    return find([&](const Listed& m) { return m.city && dnd::toLower(m.town) == dnd::toLower(note); });
}

} // namespace

bool isTown(const dnd::MapStamp& stamp) {
    const auto& towns = dnd::stamps::places();
    return std::any_of(towns.begin(), towns.end(), [&](const auto& t) { return t.id == stamp.id; });
}

bool cityChoice(State& s, const std::string& note, std::string& city) {
    if (note.empty()) return false;
    refreshList(s);
    std::vector<const Listed*> maps; // cities first
    for (const bool cities : {true, false})
        for (const Listed& l : s.list)
            if (l.city == cities && l.rel != s.ed.rel) maps.push_back(&l);
    const Listed* found = byNote(maps, note);
    std::vector<std::string> names;
    int at = -1;
    for (std::size_t i = 0; i < maps.size(); ++i) {
        names.push_back(maps[i]->name);
        if (!city.empty() && (maps[i]->image == city || maps[i]->rel == city)) at = static_cast<int>(i);
    }
    const Listed* now = at >= 0 ? maps[static_cast<std::size_t>(at)] : found;
    bool changed = false;
    ui::SectionLabel("Its city map");
    const std::string usual = found ? "By its note: " + found->name : std::string("By its note: none yet");
    if (ui::SearchCombo("##city", names, &at, usual.c_str(), ImGui::GetContentRegionAvail().x)) {
        const Listed* to = at >= 0 ? maps[static_cast<std::size_t>(at)] : nullptr;
        city = !to                 ? ""
               : to->image.empty() ? to->rel
                                   : to->image; // the picture keeps its name when the map gets another
        changed = true;
    }
    ui::Tooltip("What this place opens on the World page. By its note: the city map with that town in its settings");
    if (now) {
        if (ui::Button(ICON_FA_CITY "  Open the city map")) s.openCity = now->rel;
        if (now->image.empty())
            ui::WrapText(palette().textMuted, "It isn't published yet. The World page opens it once it is.");
    } else if (!s.listing.valid()) {
        if (ui::Button(ICON_FA_PLUS "  Make its city map")) {
            s.askNew = true;
            s.newCity = 1;
            s.newFor = note;
        }
        ui::Tooltip("A new city map that belongs to this note");
    }
    return changed;
}

void townOptions(State& s) {
    Editor& e = s.ed;
    const dnd::MapStamp& m = e.map.stamps[e.chosen.front()];
    ui::SectionLabel("Its note");
    std::string note = m.note, city = m.city;
    NotePickerOptions fits;
    fits.types = {"settlement"};
    fits.in = [&s, &m] { return noteAround(s, m.x, m.y); };
    if (noteChoice(s, "##townnote", note, fits)) forEachChosen(e, [&](dnd::MapStamp& c) { c.note = note; });
    ui::Tooltip("With a note it becomes a place on the map when you publish it, unless a label has the same note");
    if (cityChoice(s, note, city)) forEachChosen(e, [&](dnd::MapStamp& c) { c.city = city; });
}

} // namespace MyApp::mm
