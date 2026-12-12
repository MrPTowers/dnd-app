#pragma once

// Undo for deletes (#455): the toast after a delete has Undo, and Ctrl+Z (when no text field has the keyboard)
// undoes the last delete for a couple of minutes.

#include <functional>
#include <string>

namespace MyApp {

// For deletes kept in memory: shows "message" with Undo, and remembers `undo` for Ctrl+Z.
void OfferUndo(const std::string& message, std::function<void()> undo);

// For deletes saved to files: every file written while it's alive is put back by Undo (unless it changed since).
// Shows "message" with Undo when it goes out of scope, if anything was written.
class UndoableDelete {
public:
    explicit UndoableDelete(std::string message);
    ~UndoableDelete();
    UndoableDelete(const UndoableDelete&) = delete;
    UndoableDelete& operator=(const UndoableDelete&) = delete;

private:
    std::string message_;
};

// Ctrl+Z: undoes the last delete; false when there's none (or it's too old).
bool UndoLastDelete();

} // namespace MyApp
