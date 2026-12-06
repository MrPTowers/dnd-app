#!/bin/bash
# Writes assets/player_page/icon.png: the player page's home-screen icon (#334), the app's d20 on the page's
# charcoal, 512 px. Rerun after changing the app icon (src/ui/window_utils.cpp drawIcon). Needs a built app.
set -eu
"${DND_APP:-./build/DND-App}" --export-icon assets/player_page/icon.png 512 --tile
