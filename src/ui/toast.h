#pragma once

#include <functional>
#include <string>

namespace MyApp {

enum class ToastKind { Info, Success, Warning, Error };

// Shows a short notification in the bottom-right corner. If action is set, the toast shows
// a button (e.g. "Undo") that runs it.
void Toast(const std::string& message, ToastKind kind = ToastKind::Info, std::function<void()> action = {},
           const std::string& actionLabel = "Undo");

void DrawToasts(); // called once per frame by the shell

} // namespace MyApp
