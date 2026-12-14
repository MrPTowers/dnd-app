#include "core/reports.h"

#include "core/app_update.h"
#include "core/own_background.h"
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>

namespace dnd {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
std::string field(const json& j, const char* key, std::size_t limit) {
    std::string s = j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : "";
    if (s.size() > limit) {
        s.resize(limit);
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); // whole UTF-8
        if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xC0) s.pop_back();
    }
    return s;
}

json toJson(const ProblemReport& r) {
    json j = {{"id", r.id},         {"from", r.from}, {"note", r.note},       {"view", r.view},  {"version", r.version},
              {"device", r.device}, {"time", r.time}, {"picture", r.picture}, {"log", r.logTail}};
    if (!r.status.empty()) j["status"] = r.status;
    if (r.issue > 0) j["issue"] = r.issue;
    if (r.seen) j["seen"] = true;
    return j;
}

std::string encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

std::string nowText() {
    const std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", std::localtime(&t));
    return buf;
}
} // namespace

bool isReportAction(const std::string& actionJson) {
    const auto j = json::parse(actionJson, nullptr, false);
    return j.is_object() && j.value("op", std::string()) == "report";
}

std::optional<ProblemReport> reportFromAction(const std::string& actionJson, const std::string& from,
                                              std::string* jpeg) {
    const auto j = json::parse(actionJson, nullptr, false);
    if (!j.is_object() || j.value("op", std::string()) != "report") return std::nullopt;
    ProblemReport r;
    r.from = from;
    r.note = field(j, "note", kMaxReportNote);
    r.view = field(j, "view", kMaxReportView);
    r.device = field(j, "device", kMaxReportDevice);
    if (r.note.empty()) return std::nullopt;
    if (jpeg && j.contains("picture") && j["picture"].is_string()) {
        // The same checks as a background picture (a JPEG of 2 MB at most).
        json asUpload = {{"op", "lookUpload"}, {"data", j["picture"]}};
        if (auto bytes = lookUploadJpeg(asUpload.dump())) *jpeg = std::move(*bytes);
    }
    return r;
}

bool saveReport(const std::string& dir, ProblemReport& r, const std::string& jpeg) {
    std::error_code ec;
    fs::create_directories(fs::u8path(dir), ec);
    if (r.time.empty()) r.time = nowText();
    if (r.id.empty()) {
        const long long ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        r.id = "r" + std::to_string(ms);
        for (int n = 2; fs::exists(fs::u8path(dir) / (r.id + ".json"), ec); ++n)
            r.id = "r" + std::to_string(ms) + "-" + std::to_string(n);
    }
    if (!jpeg.empty()) {
        r.picture = r.id + ".jpg";
        if (!writeFileAtomic((fs::u8path(dir) / r.picture).u8string(), jpeg)) r.picture.clear();
    }
    return writeFileAtomic((fs::u8path(dir) / (r.id + ".json")).u8string(), toJson(r).dump(2));
}

std::vector<ProblemReport> listReports(const std::string& dir) {
    std::vector<ProblemReport> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
        if (entry.path().extension() != ".json") continue;
        const auto j = json::parse(readFile(entry.path().u8string()).value_or(""), nullptr, false);
        if (!j.is_object()) continue;
        const auto s = [&j](const char* k) { return j.value(k, std::string()); };
        ProblemReport r{s("id"),      s("from"), s("note"),   s("view"), s("version"), s("device"), s("time"),
                        s("picture"), s("log"),  s("status"), 0,         false};
        if (r.status != "filed" && r.status != "fixed") r.status.clear();
        if (j.contains("issue") && j["issue"].is_number_integer()) r.issue = std::max(0, j["issue"].get<int>());
        r.seen = j.value("seen", false);
        out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const ProblemReport& a, const ProblemReport& b) {
        return a.time != b.time ? a.time > b.time : a.id > b.id;
    });
    return out;
}

bool updateReport(const std::string& dir, const ProblemReport& r) {
    if (r.id.empty() || r.id.find_first_of("/\\.") != std::string::npos) return false;
    const std::string file = (fs::u8path(dir) / (r.id + ".json")).u8string();
    auto j = json::parse(readFile(file).value_or(""), nullptr, false);
    if (!j.is_object()) return false;
    const json fresh = toJson(r);
    for (const char* key : {"status", "issue", "seen"}) {
        j.erase(key);
        if (fresh.contains(key)) j[key] = fresh[key];
    }
    return writeFileAtomic(file, j.dump(2));
}

void deleteReport(const std::string& dir, const ProblemReport& r) {
    if (r.id.empty()) return;
    removeFile((fs::u8path(dir) / (r.id + ".json")).u8string());
    if (!r.picture.empty()) removeFile((fs::u8path(dir) / r.picture).u8string());
}

std::string reportMarkdown(const ProblemReport& r) {
    std::string out = r.note + "\n\n";
    out += "- **From:** " + r.from + "\n";
    if (!r.view.empty()) out += "- **Where:** " + r.view + "\n";
    if (!r.version.empty()) out += "- **Version:** " + r.version + "\n";
    if (!r.device.empty()) out += "- **Device:** " + r.device + "\n";
    out += "- **When:** " + r.time + "\n";
    if (!r.picture.empty()) out += "- **Picture:** " + r.picture + " (attach it here)\n";
    if (!r.logTail.empty()) out += "\n<details><summary>Log</summary>\n\n```\n" + r.logTail + "\n```\n</details>\n";
    return out;
}

std::string githubIssueUrl(const ProblemReport& r) {
    std::string title = r.note.substr(0, r.note.find('\n'));
    if (title.size() > 80) title = title.substr(0, 77) + "...";
    std::string body = reportMarkdown(r);
    // Addresses past ~8,000 characters fail; the log goes first, then the text is cut.
    if (encode(body).size() > 6000 && !r.logTail.empty()) {
        ProblemReport shorter = r;
        shorter.logTail = r.logTail.size() > 1500 ? "..." + r.logTail.substr(r.logTail.size() - 1500) : r.logTail;
        body = reportMarkdown(shorter);
        if (encode(body).size() > 6000) {
            shorter.logTail.clear();
            body = reportMarkdown(shorter) + "\n(The log was too long for the address: copy it from the app.)\n";
        }
    }
    while (encode(body).size() > 6000) body.resize(body.size() * 9 / 10);
    return std::string("https://github.com/") + kAppRepo + "/issues/new?title=" + encode(title) +
           "&body=" + encode(body);
}

std::string githubIssueLink(int number) {
    return std::string("https://github.com/") + kAppRepo + "/issues/" + std::to_string(number);
}

int issueNumberFrom(const std::string& text) {
    // The last run of digits: "#489", "489", ".../issues/489" (or ".../issues/489#issuecomment-1" is cut there).
    std::string t = text.substr(0, text.find("#issuecomment"));
    const auto end = t.find_last_of("0123456789");
    if (end == std::string::npos) return 0;
    auto start = end;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(t[start - 1]))) --start;
    if (end - start >= 7) return 0;
    return std::stoi(t.substr(start, end - start + 1));
}

} // namespace dnd
