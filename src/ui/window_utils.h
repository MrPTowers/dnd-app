#pragma once

#include <string>

struct GLFWwindow;

namespace MyApp {

// Sets a procedurally drawn d20-style icon on the window (no image files needed).
void SetAppIcon(GLFWwindow* window);

// Writes the current framebuffer to a PNG file. Returns false on failure.
bool SaveFramebufferPng(GLFWwindow* window, const std::string& path);

} // namespace MyApp
