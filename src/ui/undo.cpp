#include "ui/undo.h"

#include "core/storage.h"
#include "ui/toast.h"
#include "ui/vault_store.h"

#include <imgui.h>

#include <memory>

namespace MyApp {

namespace {
constexpr double kUndoSeconds = 120.0; // Ctrl+Z still works this long after the delete

struct LastDelete {
    std::shared_ptr<std::function<void()>> undo; // shared with the toast: whichever runs first, the other is a no-op
    double at = -1e9;
};

LastDelete& last() {
    static LastDelete d;
    return d;
}
} // namespace

void OfferUndo(const std::string& message, std::function<void()> undo) {
    auto shared = std::make_shared<std::function<void()>>(std::move(undo));
    last() = {shared, ImGui::GetTime()};
    Toast(message, ToastKind::Info, [shared] {
        if (!*shared) return;
        const auto run = std::move(*shared);
        *shared = nullptr;
        run();
    });
}

UndoableDelete::UndoableDelete(std::string message) : message_(std::move(message)) { dnd::beginWriteCapture(); }

UndoableDelete::~UndoableDelete() {
    auto writes = dnd::endWriteCapture();
    if (writes.empty()) return;
    OfferUndo(message_, [writes = std::move(writes)] {
        std::vector<std::string> skipped;
        dnd::restoreCapturedWrites(writes, &skipped);
        vaultStore().refreshSoon();
        if (!skipped.empty())
            Toast("Couldn't undo: " + skipped.front() + " changed since", ToastKind::Warning);
        else
            Toast("Undone", ToastKind::Success);
    });
}

bool UndoLastDelete() {
    LastDelete& d = last();
    if (!d.undo || !*d.undo || ImGui::GetTime() - d.at > kUndoSeconds) return false;
    const auto run = std::move(*d.undo);
    *d.undo = nullptr;
    run();
    return true;
}

} // namespace MyApp
