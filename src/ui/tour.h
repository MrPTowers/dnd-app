#pragma once

// The tour (#228): a few highlights over the app, offered when the first setup ends and started again from Help.

#include <imgui.h>

namespace MyApp {

void OfferTour(); // asks first
void StartTour(int stop = 1);
bool TourOpen();
bool TakeTourHome(); // true once when it starts: it's about the Home page
// What a stop is about, said where it's drawn (last frame's place is what the tour marks). Several with one name
// count as one. `scroll`: it's in a list or page that may have to scroll to it.
void TourTarget(const char* name, const ImVec2& min, const ImVec2& max, bool scroll = false);
void DrawTour(); // last, over everything else

} // namespace MyApp
