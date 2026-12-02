#include "ui/history.h"

#include "core/dice_roller.h"
#include "core/rng.h"
#include "core/talespire.h"

#include "ui/app_state.h"
#include "ui/toast.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>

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
    list.push_front({nowHHMM(), icon, tool, text, pageId, hidden});
    if (list.size() > kMaxEntries) list.pop_back();
}

const std::deque<HistoryEntry>& History() { return entries(); }

void ClearHistory() { entries().clear(); }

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
    return true;
}

bool RollToHistory(const std::string& formula, const std::string& pageId, RollTarget target, const std::string& name) {
    const auto expression = dnd::DiceExpression::parse(formula);
    if (!expression) return false;
    if (RollsGoToTaleSpire(target) && SendRollToTaleSpire(name, formula, pageId)) return true;
    static dnd::Rng rng;
    const dnd::DiceRollResult result = expression->roll(rng);
    const std::string suffix = result.critical ? "  (natural 20!)" : result.fumble ? "  (natural 1)" : "";
    Toast(ICON_FA_DICE "  " + result.breakdown + suffix, result.critical ? ToastKind::Success
                                                         : result.fumble ? ToastKind::Error
                                                                         : ToastKind::Info);
    PushHistory(pageId, ICON_FA_DICE, "Dice", result.breakdown + suffix);
    return true;
}

} // namespace MyApp
