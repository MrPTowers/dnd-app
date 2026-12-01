#pragma once

#include "core/rng.h"

// One function per tool window. Each keeps its own UI state internally.
namespace MyApp {

void RenderDCWindow(bool* open, dnd::Rng& rng);
void RenderAbilityScoreWindow(bool* open, dnd::Rng& rng);
void RenderSpellWindow(bool* open, dnd::Rng& rng);
void RenderNameWindow(bool* open, dnd::Rng& rng);
void RenderEncounterWindow(bool* open, dnd::Rng& rng);
void RenderFiveToolsWindow(bool* open, dnd::Rng& rng);
void RenderLootWindow(bool* open, dnd::Rng& rng);

} // namespace MyApp
