#include "ui/history.h"
#include "ui/tools.h"

#include "core/text.h"

#include "core/dice_roller.h"
#include "core/rng.h"
#include "core/talespire.h"

#include "ui/app_state.h"
#include "ui/toast.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <ctime>

namespace MyApp {

namespace {
std::deque<HistoryEntry>& entries() {
    static std::deque<HistoryEntry> list;
    return list;
}
constexpr std::size_t kMaxEntries = 200;

std::string nowHHMM() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[8];
    std::strftime(buffer, sizeof(buffer), "%H:%M", &local);
    return buffer;
}
} // namespace

void PushHistory(const std::string& pageId, const std::string& icon, const std::string& tool, const std::string& text,
                 bool hidden) {
    auto& list = entries();
    list.push_front({nowHHMM(), icon, tool, text, pageId, hidden, "", ""});
    if (list.size() > kMaxEntries) list.pop_back();
    if (tool == "Dice") RecordRollStats(text); // the characters' natural 20s and 1s and damage
}

const std::deque<HistoryEntry>& History() { return entries(); }

void ClearHistory() { entries().clear(); }

void RemoveHistoryIf(const std::function<bool(const HistoryEntry&)>& drop) {
    auto& list = entries();
    list.erase(std::remove_if(list.begin(), list.end(), drop), list.end());
}

void RestoreHistory(std::deque<HistoryEntry> list) {
    entries() = std::move(list);
    while (entries().size() > kMaxEntries) entries().pop_back();
}

bool RollsGoToTaleSpire(RollTarget target) {
    if (target == RollTarget::Default) return settings().rollTarget == 1;
    return target == RollTarget::TaleSpire;
}

RollTarget OtherRollTarget() { return settings().rollTarget == 1 ? RollTarget::App : RollTarget::TaleSpire; }

const char* OtherRollTargetHint() {
    return settings().rollTarget == 1 ? "Right-click: roll in the app" : "Right-click: roll in TaleSpire";
}

bool SendRollToTaleSpire(const std::string& name, const std::string& formula, const std::string& pageId) {
    const auto roll = dnd::taleSpireRoll(name, formula);
    if (!roll) {
        Toast("TaleSpire can't roll " + formula + ", so it was rolled here", ToastKind::Warning);
        return false;
    }
    if (!OpenExternal(roll->url)) {
        Toast("Couldn't open TaleSpire (is it installed?), so it was rolled here", ToastKind::Error);
        return false;
    }
    const std::string text = "Sent to TaleSpire: " + (name.empty() ? "" : name + " ") + roll->dice +
                             (roll->note.empty() ? "" : " (" + roll->note + ")");
    Toast(ICON_FA_DICE_D20 "  " + text, ToastKind::Info);
    PushHistory(pageId, ICON_FA_DICE_D20, "TaleSpire", text);
    entries().front().awaitingResult = name.empty() ? roll->dice : name;
    return true;
}

bool FillTaleSpireResult(const std::string& name, const std::string& text, const std::string& rollId) {
    auto& list = entries();
    const std::size_t window = std::min<std::size_t>(list.size(), 30); // only recent entries
    for (std::size_t i = 0; i < window; ++i) {
        HistoryEntry& e = list[i];
        if (e.awaitingResult.empty() || dnd::toLower(e.awaitingResult) != dnd::toLower(name)) continue;
        e.text = text;
        e.taleSpireRoll = rollId;
        e.awaitingResult.clear();
        if (e.tool == "Dice") RecordRollStats(text); // its result is in now
        return true;
    }
    return false;
}

void PushTaleSpireRoll(const std::string& text, const std::string& rollId, bool hidden) {
    PushHistory("dice", ICON_FA_DICE_D20, "TaleSpire", text, hidden);
    entries().front().taleSpireRoll = rollId;
}

void RemoveTaleSpireRoll(const std::string& rollId) {
    if (rollId.empty()) return;
    auto& list = entries();
    list.erase(
        std::remove_if(list.begin(), list.end(), [&](const HistoryEntry& e) { return e.taleSpireRoll == rollId; }),
        list.end());
}

namespace {
std::string rollInApp(const dnd::DiceExpression& expression, const std::string& pageId, const std::string& name,
                      dnd::DiceRollResult* out = nullptr) {
    static dnd::Rng rng;
    const dnd::DiceRollResult result = expression.roll(rng);
    if (out) *out = result;
    const std::string suffix = result.critical ? "  (natural 20!)" : result.fumble ? "  (natural 1)" : "";
    const std::string prefix = name.empty() ? "" : name + ": ";
    Toast(ICON_FA_DICE "  " + prefix + result.breakdown + suffix, result.critical ? ToastKind::Success
                                                                  : result.fumble ? ToastKind::Error
                                                                                  : ToastKind::Info);
    PushHistory(pageId, ICON_FA_DICE, "Dice", prefix + result.breakdown + suffix);
    return result.breakdown + suffix;
}
} // namespace

bool RollToHistory(const std::string& formula, const std::string& pageId, RollTarget target, const std::string& name) {
    const auto expression = dnd::DiceExpression::parse(formula);
    if (!expression) return false;
    if (RollsGoToTaleSpire(target) && SendRollToTaleSpire(name, formula, pageId)) return true;
    rollInApp(*expression, pageId, name);
    return true;
}

std::string RollInApp(const std::string& formula, const std::string& pageId, const std::string& name,
                      dnd::DiceRollResult* out) {
    const auto expression = dnd::DiceExpression::parse(formula);
    return expression ? rollInApp(*expression, pageId, name, out) : "";
}

} // namespace MyApp
