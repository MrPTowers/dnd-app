#pragma once

// The setup (#228): fills the window on a first start, and opens again from Settings. Each step can be skipped.

#include <imgui.h>

namespace MyApp {

void OpenSetup(int step = 0);
void OpenSetupOnFirstStart(); // only without a vault, and until it's been finished or put off
bool SetupOpen();
const char* SetupHelpTopic();           // the app page whose help fits the step
void LeaveSetup();                      // puts it off; what's done stays
void OpenSetupCloudGuide(int page = 0); // the last step, at "Player pages anywhere" with its pictures
bool SetupUnfinished();                 // put off with something left: Home shows the card
void DrawSetupCard();
void DrawSetupWindow(const ImVec2& pos, const ImVec2& size); // in place of the sidebar and the page

} // namespace MyApp
