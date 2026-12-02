#pragma once

// The TaleSpire Symbiote connection, on the app side: turned on per session, it receives events
// from the DnD Toolbox Symbiote and hands it the app's state.

#include <nlohmann/json.hpp>

#include <functional>
#include <string>

namespace MyApp {

bool SymbioteConnected(); // the server is on and the Symbiote reached it recently
bool SymbioteListening(); // the server is on
void StartSymbioteLink(); // this session only
void StopSymbioteLink();
void SymbioteTick();                                 // once per frame: handles events, refreshes the state
void DispatchSymbioteEvent(const std::string& json); // runs the handlers for one event
void DrawSymbioteSettings();                         // the Settings card body
void DrawSymbioteStatus();                           // the status bar item (nothing while off)

// Handles events of one type ({"type": "...", ...}) from the Symbiote, on the UI thread.
void OnSymbioteEvent(const std::string& type, std::function<void(const nlohmann::json&)> handler);
// Adds `key` to the state the Symbiote reads; `build` runs about twice a second while connected.
void AddSymbioteState(const std::string& key, std::function<nlohmann::json()> build);

} // namespace MyApp
