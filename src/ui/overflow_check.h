// Overflow check for screenshots: finds content that doesn't fit its container, so layout bugs (a button
// pushed past a header's edge, a name cut mid-letter in a narrow column) show up without looking at every page.
//
// Two sources, both read on the frame being captured:
// - items with an ID (buttons, inputs, selectables) that stick out of their window's content area (inside the
//   padding, where cards draw their frame) or table cell, through
//   ImGui's item hooks (IMGUI_ENABLE_TEST_ENGINE);
// - text cut at a clip edge (a window, child or table column): glyphs straddling their draw command's clip
//   rectangle in the frame's draw data. Text drawn through FitText() never straddles: it ends in "...".
// Only the horizontal direction counts; content below the fold is normal scrolling.

#pragma once

#include <cstdio>
#include <string>
#include <vector>

struct ImDrawData;

namespace MyApp {

void EnableOverflowCheck(bool on);
// The problems found in the frame just rendered, one line each ("window 'Characters##page': text cut at
// right edge around (812, 455)").
std::vector<std::string> OverflowProblems(const ImDrawData* drawData);
void PrintOverflowReport(const ImDrawData* drawData, std::FILE* out);
// Text clipped on purpose inside this rectangle (screen coordinates, this frame) isn't a problem, e.g. the HP
// bar's label drawn in two colours split at the fill.
void IgnoreOverflowIn(float minX, float minY, float maxX, float maxY);

} // namespace MyApp
