#include "ui/app_state.h"

namespace MyApp {

dnd::Settings& settings() {
    static dnd::Settings s = dnd::loadSettings();
    return s;
}

void saveSettings() { dnd::saveSettings(settings()); }

} // namespace MyApp
