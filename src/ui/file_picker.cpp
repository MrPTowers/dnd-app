#include "ui/file_picker.h"

#include <portable-file-dialogs.h>

namespace MyApp {

struct FilePicker::Dialogs {
    std::unique_ptr<pfd::open_file> open;
    std::unique_ptr<pfd::save_file> save;
    std::unique_ptr<pfd::select_folder> folder;
};

FilePicker::FilePicker() : d_(std::make_unique<Dialogs>()) {}
FilePicker::~FilePicker() = default;
FilePicker::FilePicker(FilePicker&&) noexcept = default;
FilePicker& FilePicker::operator=(FilePicker&&) noexcept = default;

bool FilePicker::available() { return pfd::settings::available(); }

void FilePicker::openFile(const std::string& title, const std::string& start, const std::vector<std::string>& filters) {
    if (busy()) return;
    d_->open = std::make_unique<pfd::open_file>(title, start, filters);
}

void FilePicker::saveFile(const std::string& title, const std::string& defaultPath,
                          const std::vector<std::string>& filters) {
    if (busy()) return;
    d_->save = std::make_unique<pfd::save_file>(title, defaultPath, filters);
}

void FilePicker::selectFolder(const std::string& title, const std::string& start) {
    if (busy()) return;
    d_->folder = std::make_unique<pfd::select_folder>(title, start);
}

bool FilePicker::busy() const { return d_ && (d_->open || d_->save || d_->folder); }

bool FilePicker::done(std::string& path) {
    if (!d_) return false;
    if (d_->open && d_->open->ready(0)) {
        const auto files = d_->open->result();
        d_->open.reset();
        path = files.empty() ? "" : files.front();
        return true;
    }
    if (d_->save && d_->save->ready(0)) {
        path = d_->save->result();
        d_->save.reset();
        return true;
    }
    if (d_->folder && d_->folder->ready(0)) {
        path = d_->folder->result();
        d_->folder.reset();
        return true;
    }
    return false;
}

} // namespace MyApp
