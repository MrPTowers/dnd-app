#pragma once

#include "core/dice_roller.h"

#include <deque>
#include <functional>
#include <string>

namespace MyApp {

// One result produced by any tool (a DC roll, a set of ability scores, loot, ...).
struct HistoryEntry {
    std::string time;           // "21:42"
    std::string icon;           // tool icon
    std::string tool;           // tool label
    std::string text;           // one-line summary
    std::string pageId;         // page that produced it
    bool hidden = false;        // GM-only roll (kept off the player view)
    std::string taleSpireRoll;  // TaleSpire roll id (rolls reported by the Symbiote), "" if none
    std::string awaitingResult; // name of a roll sent to TaleSpire whose result hasn't come back
};

// Adds an entry to the global roll history (most recent first, capped).
void PushHistory(const std::string& pageId, const std::string& icon, const std::string& tool, const std::string& text,
                 bool hidden = false);
const std::deque<HistoryEntry>& History();
void ClearHistory();
// Removes the entries `drop` returns true for (one character's rolls, say).
void RemoveHistoryIf(const std::function<bool(const HistoryEntry&)>& drop);
// Where a roll goes: the Settings choice (Default), or a one-off override.
enum class RollTarget { Default, App, TaleSpire };
bool RollsGoToTaleSpire(RollTarget target = RollTarget::Default);
// The other place from the Settings choice (for a one-off "roll it there instead").
RollTarget OtherRollTarget();
// "Right-click: roll in TaleSpire" / "...in the app", for tooltips on roll buttons.
const char* OtherRollTargetHint();
// Opens a talespire://dice link for `formula` so the dice land in TaleSpire, and logs "Sent to
// TaleSpire". Returns false (with a toast) when TaleSpire can't take the formula; the caller then
// rolls in the app.
bool SendRollToTaleSpire(const std::string& name, const std::string& formula, const std::string& pageId);

// Rolls a Dice Roller formula ("4d6kh3", "1d20+5"), shows the breakdown in a toast and adds it
// to the history under `pageId` (as "<name>: <breakdown>" when named); or sends it to TaleSpire, depending on `target`.
// Returns false (and does nothing) if the formula doesn't parse.
bool RollToHistory(const std::string& formula, const std::string& pageId, RollTarget target = RollTarget::Default,
                   const std::string& name = "");

// Rolls `formula` in the app, shows it in a toast and adds "<name>: <breakdown>" to the history.
// Returns the breakdown ("1d20+2 [13] + 2 = 15"), or "" if the formula doesn't parse.
// `out` (optional) gets the full result: total, natural 20 or 1.
std::string RollInApp(const std::string& formula, const std::string& pageId, const std::string& name,
                      dnd::DiceRollResult* out = nullptr);

// A TaleSpire roll came back (through the Symbiote): fills in the latest "Sent to TaleSpire" entry
// for a roll named `name` that is still waiting (sent in the last few minutes). False if none.
bool FillTaleSpireResult(const std::string& name, const std::string& text, const std::string& rollId);
// Adds a roll reported by the Symbiote.
void PushTaleSpireRoll(const std::string& text, const std::string& rollId, bool hidden);
// Removes the entries of a TaleSpire roll that was taken back out of the tray.
void RemoveTaleSpireRoll(const std::string& rollId);

// Replaces the history (most recent first), e.g. when restoring the saved session.
void RestoreHistory(std::deque<HistoryEntry> entries);

} // namespace MyApp
