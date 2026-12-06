#pragma once

// The system's file dialogs (portable-file-dialogs) without blocking the frame: start one, then poll done() every
// frame until it closes. One dialog at a time per FilePicker.

#include <memory>
#include <string>
#include <vector>

namespace MyApp {

class FilePicker {
public:
    FilePicker();
    ~FilePicker();
    FilePicker(FilePicker&&) noexcept;
    FilePicker& operator=(FilePicker&&) noexcept;

    // Whether this system has file dialogs at all (a desktop session with zenity/kdialog on Linux).
    static bool available();

    // `filters` are pairs of a name and patterns: {"JSON", "*.json"}. `start` is a folder or file to open at.
    void openFile(const std::string& title, const std::string& start = "",
                  const std::vector<std::string>& filters = {});
    void saveFile(const std::string& title, const std::string& defaultPath,
                  const std::vector<std::string>& filters = {});
    void selectFolder(const std::string& title, const std::string& start = "");

    bool busy() const; // a dialog is open
    // True once, when the dialog closes: `path` is what was chosen ("" when cancelled). Then the picker is free.
    bool done(std::string& path);

private:
    struct Dialogs;
    std::unique_ptr<Dialogs> d_;
};

} // namespace MyApp
