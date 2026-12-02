#pragma once

// Sharing the Player View over the internet with a Cloudflare quick tunnel (cloudflared, no
// account): it gives a random https://*.trycloudflare.com address that forwards to the local server.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

// The cloudflared download for this system (Cloudflare's GitHub releases), "" if unsupported.
std::string cloudflaredDownloadUrl();
// The command that opens a quick tunnel to http://localhost:<port>.
std::vector<std::string> cloudflaredCommand(const std::string& program, int port);
// The tunnel's public address from cloudflared's output ("https://abc-def.trycloudflare.com"), if
// it's there yet.
std::optional<std::string> tunnelAddressFromLog(const std::string& log);

// Why cloudflared stopped, from its output, in plain words ("" if the log doesn't say).
std::string tunnelFailureFromLog(const std::string& log);

} // namespace dnd
