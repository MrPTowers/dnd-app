#include "core/whispers.h"

#include "core/sessions.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>

namespace dnd {

using json = nlohmann::json;

bool Whisper::operator==(const Whisper& o) const {
    return character == o.character && fromDm == o.fromDm && text == o.text && timeMs == o.timeMs && read == o.read &&
           inNote == o.inNote;
}

std::string whispersToJson(const Whispers& w) {
    json list = json::array();
    for (const auto& x : w.list)
        list.push_back({{"character", x.character},
                        {"fromDm", x.fromDm},
                        {"text", x.text},
                        {"time", x.timeMs},
                        {"read", x.read},
                        {"inNote", x.inNote}});
    return json{{"whispers", list}}.dump(1);
}

Whispers whispersFromJson(const std::string& text) {
    Whispers w;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("whispers") || !j["whispers"].is_array()) return w;
    for (const auto& x : j["whispers"]) {
        if (!x.is_object()) continue;
        Whisper one;
        one.character = x.value("character", std::string());
        one.fromDm = x.value("fromDm", false);
        one.text = x.value("text", std::string());
        one.timeMs = x.value("time", 0LL);
        one.read = x.value("read", false);
        one.inNote = x.value("inNote", false);
        if (!one.character.empty() && !one.text.empty()) w.list.push_back(std::move(one));
    }
    return w;
}

namespace {
std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
// Cut at a UTF-8 character boundary.
std::string cut(std::string s, std::size_t max) {
    if (s.size() <= max) return s;
    std::size_t n = max;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    s.resize(n);
    return s;
}
} // namespace

bool addWhisper(Whispers& w, const std::string& character, bool fromDm, const std::string& text, long long timeMs) {
    std::string t = cut(trimmed(text), kWhisperMaxText);
    // One line in the note and the chat: newlines become spaces; "%%" would end the hidden comment.
    for (auto& ch : t)
        if (ch == '\n' || ch == '\r') ch = ' ';
    for (std::size_t at; (at = t.find("%%")) != std::string::npos;) t.replace(at, 2, "%");
    if (t.empty() || character.empty()) return false;
    w.list.push_back({character, fromDm, t, timeMs, false, false});
    if (w.list.size() > kWhisperMaxCount)
        w.list.erase(w.list.begin(), w.list.begin() + static_cast<long>(w.list.size() - kWhisperMaxCount));
    return true;
}

bool markWhispersRead(Whispers& w, const std::string& character, bool byDm) {
    bool changed = false;
    for (auto& x : w.list)
        if (x.character == character && x.fromDm != byDm && !x.read) x.read = changed = true;
    return changed;
}

int unreadWhispers(const Whispers& w, const std::string& character, bool forDm) {
    int n = 0;
    for (const auto& x : w.list)
        if (!x.read && x.fromDm != forDm && (character.empty() || x.character == character)) ++n;
    return n;
}

std::string whisperThreadJson(const Whispers& w, const std::string& character) {
    json out = json::array();
    for (const auto& x : w.list)
        if (x.character == character)
            out.push_back({{"fromDm", x.fromDm}, {"text", x.text}, {"time", x.timeMs}, {"read", x.read}});
    return out.dump();
}

bool isWhisperAction(const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object()) return false;
    const std::string op = j.value("op", std::string());
    return op == "whisper" || op == "whisperRead";
}

bool applyWhisperAction(Whispers& w, const std::string& character, const std::string& body, long long timeMs,
                        std::string* refusal) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object()) return false;
    const std::string op = j.value("op", std::string());
    if (op == "whisperRead") return markWhispersRead(w, character, false);
    if (op != "whisper") return false;
    const std::string text = j.contains("text") && j["text"].is_string() ? j["text"].get<std::string>() : "";
    if (!addWhisper(w, character, false, text, timeMs)) {
        if (refusal) *refusal = "write something first";
        return false;
    }
    return true;
}

std::string whisperNoteLine(const Whisper& w, int utcOffsetMinutes) {
    const long long minutes = w.timeMs / 60000 + utcOffsetMinutes;
    const int inDay = static_cast<int>(((minutes % 1440) + 1440) % 1440);
    char clock[8];
    std::snprintf(clock, sizeof(clock), "%02d:%02d", inDay / 60, inDay % 60);
    return std::string("%% ") + clock + " " + (w.fromDm ? "DM to " + w.character : w.character + " to the DM") + ": " +
           w.text + " %%";
}

std::string addWhisperLines(const std::string& noteText, const std::vector<std::string>& lines) {
    if (lines.empty()) return noteText;
    // Find "### Whispers" inside the DnD Toolbox section; append after its last line.
    std::vector<std::string> all;
    for (std::size_t a = 0;;) {
        const std::size_t b = noteText.find('\n', a);
        all.push_back(noteText.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    if (!all.empty() && all.back().empty()) all.pop_back();
    for (auto& l : all)
        if (!l.empty() && l.back() == '\r') l.pop_back();
    int toolbox = -1, block = -1;
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const std::string& l = all[static_cast<std::size_t>(i)];
        if (l == "## DnD Toolbox")
            toolbox = i, block = -1;
        else if (toolbox >= 0 && l.rfind("## ", 0) == 0)
            toolbox = -1;
        else if (toolbox >= 0 && l == "### Whispers")
            block = i;
    }
    if (block < 0) return appendToToolboxSection(noteText, "Whispers", lines);
    std::size_t end = all.size(); // the next heading after the block
    for (std::size_t i = static_cast<std::size_t>(block) + 1; i < all.size(); ++i)
        if (all[i].rfind("#", 0) == 0) {
            end = i;
            break;
        }
    while (end > static_cast<std::size_t>(block) + 1 && trimmed(all[end - 1]).empty()) --end;
    std::string out;
    for (std::size_t i = 0; i < end; ++i) out += all[i] + "\n";
    if (end == static_cast<std::size_t>(block) + 1) out += "\n";
    for (const auto& l : lines) out += l + "\n";
    if (end < all.size()) out += "\n";
    for (std::size_t i = end; i < all.size(); ++i) {
        if (i == end && trimmed(all[i]).empty()) continue;
        out += all[i] + "\n";
    }
    return out;
}

} // namespace dnd
