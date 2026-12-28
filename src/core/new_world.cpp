#include "core/new_world.h"

#include "core/folder_layout.h"
#include "core/world_settings.h"

#include "core/new_campaign.h"
#include "core/reorganize.h" // isProtectedFolder
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"

#include <algorithm>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

namespace dnd {

namespace {
bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}
} // namespace

bool validWorldName(const std::string& name, std::string* why) {
    if (!validCampaignName(name, why)) return false;
    if (equalsIgnoreCase(name, "Campaigns") || equalsIgnoreCase(name, "DnD Toolbox") || isProtectedFolder(name))
        return fail(why, "The app uses that folder name for something else");
    return true;
}

std::string newCalendarNote(const std::string& world, const NewWorldCalendar& calendar) {
    const int months = std::clamp(calendar.months, 1, kMostNewMonths);
    const int days = std::clamp(calendar.daysPerMonth, 1, kMostNewMonthDays);
    const int week = std::clamp(calendar.weekdays, 1, kMostNewWeekdays);
    std::string out =
        "---\ntags:\n  - lore\n---\n# " + world + " Calendar\n\n## Months\n" + std::to_string(days) + " days each\n";
    for (int m = 1; m <= months; ++m) out += std::to_string(m) + ". Month " + std::to_string(m) + "\n";
    out += "\n## Days\n" + std::to_string(week) + " day weeks\n";
    for (int d = 1; d <= week; ++d) out += std::to_string(d) + ". \n";
    return out;
}

bool createWorld(const std::string& vaultRoot, const NewWorld& spec, std::string* error) {
    std::string why;
    if (!validWorldName(spec.name, &why)) return fail(error, why);
    const fs::path root = fs::u8path(vaultRoot);
    const fs::path dir = root / fs::u8path(spec.name);
    std::error_code ec;
    if (fs::exists(dir, ec)) return fail(error, "There's already a folder called \"" + spec.name + "\"");
    std::vector<std::string> folders = nestedLayoutFolders();
    if (spec.folders) folders = *spec.folders;
    folders.emplace_back("Campaigns");
    for (const auto& sub : folders) {
        fs::create_directories(dir / fs::u8path(sub), ec);
        if (ec) return fail(error, "Couldn't make " + (dir / fs::u8path(sub)).u8string() + ": " + ec.message());
    }
    WorldSettings settings;
    settings.noteIds = true;
    if (!spec.folders) settings.folders = nestedLayoutRules(); // a template's folders are another world's layout
    if (!writeFileAtomic((root / fs::u8path(worldSettingsPath(spec.name))).u8string(), serializeWorldSettings(settings),
                         error))
        return false;
    const auto note = [&](const std::string& kind) { return (dir / fs::u8path(spec.name + kind + ".md")).u8string(); };
    const std::string calendar = !spec.calendarNote.empty() ? spec.calendarNote
                                 : spec.withCalendar        ? newCalendarNote(spec.name, spec.calendar)
                                                            : "";
    if (!calendar.empty() && !writeFileAtomic(note(" Calendar"), calendar, error)) return false;
    if (!writeFileAtomic(note(" Timeline"), "---\ntags:\n  - lore\n---\n", error)) return false;
    std::string homebrew = spec.homebrew;
    if (spec.copyHomebrew)
        homebrew = readFile((root / fs::u8path(worldHomebrewPath(spec.homebrewFrom))).u8string()).value_or("");
    if (!homebrew.empty()) {
        WorldHomebrew brew = WorldHomebrew::fresh(spec.name); // its own source, so the two stay apart
        if (brew.import(homebrew, error) < 0) return false;
        brew.touch(static_cast<long long>(std::time(nullptr)));
        const fs::path to = root / fs::u8path(worldHomebrewPath(spec.name));
        fs::create_directories(to.parent_path(), ec);
        if (!writeFileAtomic(to.u8string(), brew.dump(), error)) return false;
    }
    return true;
}

} // namespace dnd
