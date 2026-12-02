#include "core/tunnel.h"

#include <cctype>

namespace dnd {

std::string cloudflaredDownloadUrl() {
    const std::string base = "https://github.com/cloudflare/cloudflared/releases/latest/download/";
#if defined(_WIN32)
    return base + "cloudflared-windows-amd64.exe";
#elif defined(__linux__) && defined(__aarch64__)
    return base + "cloudflared-linux-arm64";
#elif defined(__linux__) && defined(__x86_64__)
    return base + "cloudflared-linux-amd64";
#else
    return "";
#endif
}

std::vector<std::string> cloudflaredCommand(const std::string& program, int port) {
    return {program, "tunnel", "--no-autoupdate", "--url", "http://localhost:" + std::to_string(port)};
}

std::optional<std::string> tunnelAddressFromLog(const std::string& log) {
    const std::string suffix = ".trycloudflare.com";
    std::size_t at = 0;
    while ((at = log.find(suffix, at)) != std::string::npos) {
        std::size_t start = at;
        while (start > 0 && (std::isalnum(static_cast<unsigned char>(log[start - 1])) || log[start - 1] == '-'))
            --start;
        const std::string scheme = "https://";
        if (start >= scheme.size() && log.compare(start - scheme.size(), scheme.size(), scheme) == 0 && start < at &&
            log.compare(start, 4, "api.") != 0)
            return log.substr(start - scheme.size(), at + suffix.size() - (start - scheme.size()));
        at += suffix.size();
    }
    return std::nullopt;
}

std::string tunnelFailureFromLog(const std::string& log) {
    if (log.find("status 429") != std::string::npos)
        return "Cloudflare is busy (too many quick tunnels right now): try again in a few minutes";
    if (log.find("no such host") != std::string::npos || log.find("dial tcp") != std::string::npos)
        return "couldn't reach Cloudflare: check the internet connection";
    // The last line that says something failed.
    std::size_t end = log.size();
    while (end > 0) {
        const std::size_t start = log.rfind('\n', end - 1) == std::string::npos ? 0 : log.rfind('\n', end - 1) + 1;
        const std::string line = log.substr(start, end - start);
        if (line.find("failed") != std::string::npos || line.find("ERR") != std::string::npos) return line;
        if (start == 0) break;
        end = start - 1;
    }
    return "";
}

} // namespace dnd
