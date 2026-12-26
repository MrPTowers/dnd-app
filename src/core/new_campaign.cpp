#include "core/new_campaign.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <filesystem>

namespace fs = std::filesystem;

namespace dnd {

const std::vector<std::string> kCarriedCampaignSettings = {"crit", "downtime", "encumbrance", "leveling", "weather"};

namespace {
std::string parentOf(const std::string& folder) {
    const std::size_t slash = folder.rfind('/');
    return slash == std::string::npos ? "" : folder.substr(0, slash);
}
std::string lastOf(const std::string& folder) {
    const std::size_t slash = folder.rfind('/');
    return slash == std::string::npos ? folder : folder.substr(slash + 1);
}
fs::path pathOf(const std::string& vaultRoot, const std::string& folder) {
    return folder.empty() ? fs::u8path(vaultRoot) : fs::u8path(vaultRoot) / fs::u8path(folder);
}
bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}
} // namespace

std::string campaignsFolderOf(const std::string& campaignFolder) {
    // The nearest "Campaigns" folder above it, else its parent.
    std::string up = parentOf(campaignFolder);
    for (std::string at = up; !at.empty(); at = parentOf(at))
        if (toLower(lastOf(at)) == "campaigns") return at;
    return up;
}

std::string worldNameOf(const std::string& campaignsFolder) {
    if (toLower(lastOf(campaignsFolder)) == "campaigns") return lastOf(parentOf(campaignsFolder));
    return lastOf(campaignsFolder);
}

bool validCampaignName(const std::string& name, std::string* why) {
    const std::string t = trim(name);
    if (t.empty()) return fail(why, "Give it a name");
    if (t != name) return fail(why, "No spaces at the start or the end");
    if (t == "." || t == ".." || t[0] == '.') return fail(why, "It can't start with a dot");
    if (t.back() == '.') return fail(why, "It can't end with a dot");
    for (const char c : t)
        if (std::string("/\\:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32)
            return fail(why, std::string("It can't have ") +
                                 (c < 32 ? std::string("control characters") : std::string(1, c)) + " in it");
    if (t.size() > 120) return fail(why, "That's too long for a folder name");
    return true;
}

std::string createCampaign(const std::string& vaultRoot, const NewCampaign& spec, std::string* error) {
    std::string why;
    if (!validCampaignName(spec.name, &why)) return fail(error, why), "";
    std::string folder = spec.parent.empty() ? spec.name : spec.parent + "/" + spec.name;
    const fs::path dir = pathOf(vaultRoot, folder);
    std::error_code ec;
    if (fs::exists(dir, ec)) return fail(error, "There's already a folder called \"" + spec.name + "\" there"), "";
    // The usual layout.
    for (const char* sub : {"PCs", "Sessions", "Misc Docs"}) {
        fs::create_directories(dir / sub, ec);
        if (ec) return fail(error, "Couldn't make " + (dir / sub).u8string() + ": " + ec.message()), "";
    }
    for (const char* note : {"Session Prep.md", "Future Plans.md"})
        if (!writeFileAtomic((dir / note).u8string(), "", error)) return "";
    auto campaign = Campaign::open(vaultRoot, folder, true, error);
    if (!campaign) return "";
    if (!spec.gameDate.empty() && !campaign->setProperty("game-date", spec.gameDate, error)) return "";

    const fs::path fromData = spec.from.empty() ? fs::path() : pathOf(vaultRoot, spec.from) / "DnD Toolbox";
    const fs::path toData = fs::u8path(campaign->dataDir());
    if (spec.copySettings && !spec.from.empty()) {
        if (const auto text = readFile((fromData / "Campaign.md").u8string())) {
            const Note old = Note::parse(*text);
            for (const auto& key : kCarriedCampaignSettings)
                if (const auto v = old.get(key); v && !v->empty() && !campaign->setProperty(key, *v, error)) return "";
            // Layout overrides: the old campaign's folder becomes the new one's. In another world (#441) the ones that
            // point elsewhere in the old world stay behind.
            const bool sameWorld = campaignsFolderOf(spec.from) == spec.parent;
            for (const auto& prop : old.properties()) {
                if (prop.key.rfind("folder-", 0) != 0 || prop.value.empty()) continue;
                std::string v = prop.value;
                const bool inCampaign = v == spec.from || v.rfind(spec.from + "/", 0) == 0;
                if (!inCampaign && !sameWorld) continue;
                if (inCampaign) v.replace(0, spec.from.size(), folder);
                if (!campaign->setProperty(prop.key, v, error)) return "";
            }
        }
        if (const auto macros = readFile((fromData / "Dice Macros.md").u8string()))
            if (!writeFileAtomic((toData / "Dice Macros.md").u8string(), *macros, error)) return "";
        // The player page's house rules and links; its description and schedule are the old campaign's.
        if (const auto page = readFile((fromData / "Player page.md").u8string())) {
            PlayerPageInfo info = parsePlayerPage(*page);
            info.description.clear();
            info.schedule.clear();
            if (!info.empty() && !writeFileAtomic((toData / "Player page.md").u8string(), playerPageText(info), error))
                return "";
        }
    }
    // Characters: the same character, with a new player link (the old one stays the old campaign's).
    for (const auto& name : spec.characters) {
        const fs::path src = fromData / "Characters" / fs::u8path(name + ".json");
        const auto text = readFile(src.u8string());
        if (!text) return fail(error, "Couldn't read " + src.u8string()), "";
        nlohmann::json j = nlohmann::json::parse(*text, nullptr, false);
        if (j.is_discarded() || !j.is_object()) return fail(error, src.u8string() + " isn't a character file"), "";
        j.erase("playerToken");
        const std::string portrait = j.value("portrait", "");
        if (!portrait.empty() && !isWebPortrait(portrait) && !fs::u8path(portrait).is_absolute()) {
            const fs::path from = fromData / "Characters" / fs::u8path(portrait);
            const fs::path to = toData / "Characters" / fs::u8path(portrait);
            fs::create_directories(to.parent_path(), ec);
            if (fs::exists(from, ec)) fs::copy_file(from, to, fs::copy_options::skip_existing, ec);
        }
        if (!writeFileAtomic((toData / "Characters" / fs::u8path(name + ".json")).u8string(), j.dump(2), error))
            return "";
    }
    return folder;
}

} // namespace dnd
