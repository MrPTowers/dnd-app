// Printable cards (#253): asks where to save the PDF of card sheets, writes it and opens it.

#include "core/cards.h"
#include "core/storage.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/window_utils.h"

#include <portable-file-dialogs.h>

#include <filesystem>
#include <memory>

namespace MyApp {

namespace {

struct PrintJob {
    std::unique_ptr<pfd::save_file> picker;
    std::vector<dnd::PrintCard> cards;
};

PrintJob& job() {
    static PrintJob j;
    return j;
}

} // namespace

bool CanPrintCards() { return !job().picker && pfd::settings::available(); }

void PrintCards(std::vector<dnd::PrintCard> cards, const std::string& name) {
    PrintJob& j = job();
    if (j.picker || cards.empty()) return;
    j.cards = std::move(cards);
    j.picker = std::make_unique<pfd::save_file>("Save the cards as a PDF", name + ".pdf",
                                                std::vector<std::string>{"PDF", "*.pdf"});
}

void PrintCardsTick() {
    PrintJob& j = job();
    if (!j.picker || !j.picker->ready(0)) return;
    std::string target = j.picker->result();
    j.picker.reset();
    const auto cards = std::move(j.cards);
    j.cards.clear();
    if (target.empty()) return;
    if (std::filesystem::u8path(target).extension().empty()) target += ".pdf";
    int printed = 0;
    for (const auto& c : cards) printed += dnd::printedCardCount(c);
    std::string error;
    if (dnd::writeFileAtomic(target, dnd::cardsPdf(cards), &error)) {
        const int pages = (printed + 8) / 9;
        Toast("Saved " + std::to_string(printed) + (printed == 1 ? " card" : " cards") + " on " +
                  std::to_string(pages) + (pages == 1 ? " page" : " pages") + " as " + target,
              ToastKind::Success);
        OpenExternal(target);
    } else {
        Toast("Couldn't save the cards: " + error, ToastKind::Error);
    }
}

} // namespace MyApp
