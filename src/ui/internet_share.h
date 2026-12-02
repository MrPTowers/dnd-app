#pragma once

// Sharing the Player View over the internet (Cloudflare quick tunnel), on top of network sharing.

#include <string>

namespace MyApp {

// The "Share over the internet" switch and link, drawn under network sharing while it's on.
// `port` / `code` are the network server's.
void DrawInternetSharing(int port, const std::string& code);
void StopInternetSharing(); // also called when network sharing stops
void InternetSharingTick(); // once per frame: download / start-up progress
// "https://....trycloudflare.com/" while internet sharing is running, else "".
std::string InternetSharingBaseUrl();

} // namespace MyApp
