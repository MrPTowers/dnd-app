#pragma once

#include "core/settings.h"

namespace MyApp {

// User settings loaded at startup and saved on change / exit.
dnd::Settings& settings();
void saveSettings();

} // namespace MyApp
