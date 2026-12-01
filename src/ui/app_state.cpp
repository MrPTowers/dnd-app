#include "ui/app_state.h"

#include "core/log.h"
#include "core/user_paths.h"

namespace MyApp {

dnd::Settings& settings() {
    static dnd::Settings s = dnd::loadSettings();
    return s;
}

void saveSettings() {
    if (!dnd::saveSettings(settings())) dnd::log::error("Couldn't save settings to " + dnd::userConfigDir());
}

} // namespace MyApp
