// The Reference's Books tab: every 5etools rulebook and adventure, read chapter by chapter with a
// contents list, search and hover cards on linked terms. A book's text downloads the first time it opens.

#include "core/bestiary.h"
#include "core/books.h"
#include "core/data_update.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/application.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <set>
#include <thread>

namespace MyApp {

namespace {

namespace fs = std::filesystem;

// A downloaded book with its chapters cut into blocks, and what the reader learned drawing them.
struct LoadedBook {
    dnd::Book book;
    std::vector<std::vector<dnd::BookBlock>> blocks;  // per chapter
    std::vector<std::vector<std::size_t>> textLength; // per chapter and block: for height estimates
    std::vector<std::vector<float>> heights;          // measured heights (0 = not drawn yet)
    float measuredAt = 0.0f;                          // the text width the heights are for
};

// A background job: fetches missing files, then (for a book) reads and parses it.
struct Job {
    std::vector<std::string> files; // relative to the data folder
    bool parseBook = false;
    std::atomic<bool> done{false};
    std::string error;
    std::shared_ptr<LoadedBook> result;
};

struct BooksState {
    std::vector<dnd::BookInfo> books; // both indexes, in reading order
    int indexFor = -1;                // fiveTools generation the index was read for
    bool indexMissing = false;
    std::set<std::string> downloaded; // ids whose text is on disk
    std::string query;                // book list search
    std::set<std::string> openGroups = {"Core rules"};

    std::string openId; // the book in the reader ("" = none)
    std::shared_ptr<LoadedBook> book;
    int chapter = 0;
    std::string bookQuery, hitsFor;
    std::vector<dnd::BookHit> hits;

    // Scrolling to a block for a few frames (the heights above it settle as they get drawn).
    int target = -1, targetFrames = 0;
    std::string targetHeader; // a heading to find once the book is loaded
    int flashBlock = -1;
    double flashUntil = 0.0;
    int topBlock = 0; // the first visible block (for bookmarks)

    std::shared_ptr<Job> job;
    std::string jobFor; // "index" or a book id
    std::string error;  // the last failure, for the reader
};

BooksState& state() {
    static BooksState s;
    return s;
}

std::string dataDir() { return fiveTools().path(); }

std::string rawUrl(const std::string& rel) {
    return std::string("https://raw.githubusercontent.com/") + dnd::kFiveToolsRepo + "/main/data/" + rel;
}

void startJob(BooksState& s, const std::string& what, std::vector<std::string> files, bool parse) {
    if (s.job) return;
    auto job = std::make_shared<Job>();
    job->files = std::move(files);
    job->parseBook = parse;
    s.job = job;
    s.jobFor = what;
    s.error.clear();
    std::thread([job, dir = dataDir()] {
        const fs::path base = fs::u8path(dir);
        for (const auto& rel : job->files) {
            const fs::path target = base / fs::u8path(rel);
            std::error_code ec;
            if (fs::exists(target, ec)) continue;
            fs::create_directories(target.parent_path(), ec);
            const fs::path part = fs::u8path(target.u8string() + ".part");
            if (std::string error = dnd::downloadFile(rawUrl(rel), part.u8string()); !error.empty()) {
                fs::remove(part, ec);
                job->error = "Couldn't download it: " + error;
                job->done = true;
                return;
            }
            fs::rename(part, target, ec);
            if (ec) {
                job->error = "Couldn't save it: " + ec.message();
                job->done = true;
                return;
            }
        }
        if (job->parseBook && !job->files.empty()) {
            const std::string path = (base / fs::u8path(job->files.front())).u8string();
            auto loaded = std::make_shared<LoadedBook>();
            loaded->book = dnd::parseBook(dnd::readFile(path).value_or(""));
            if (loaded->book.chapters.empty()) {
                std::error_code ec;
                fs::remove(fs::u8path(path), ec); // a broken download: fetch it again next time
                job->error = "The book's file couldn't be read. Try again to download it again.";
            } else {
                for (const auto& chapter : loaded->book.chapters) {
                    loaded->blocks.push_back(dnd::chapterBlocks(chapter));
                    std::vector<std::size_t> lengths;
                    lengths.reserve(loaded->blocks.back().size());
                    for (const auto& b : loaded->blocks.back()) lengths.push_back(dnd::blockPlainText(b).size());
                    loaded->textLength.push_back(std::move(lengths));
                    loaded->heights.emplace_back(loaded->blocks.back().size(), 0.0f);
                }
                job->result = std::move(loaded);
            }
        }
        job->done = true;
    }).detach();
}

void refreshDownloaded(BooksState& s) {
    s.downloaded.clear();
    const fs::path base = fs::u8path(dataDir());
    std::error_code ec;
    for (const auto& b : s.books)
        if (fs::exists(base / fs::u8path(b.filePath()), ec)) s.downloaded.insert(b.id);
}

void loadIndex(BooksState& s) {
    s.indexFor = fiveTools().generation;
    const fs::path base = fs::u8path(dataDir());
    const auto books = dnd::readFile((base / "books.json").u8string());
    const auto adventures = dnd::readFile((base / "adventures.json").u8string());
    s.indexMissing = !books || !adventures;
    std::vector<dnd::BookInfo> all = dnd::parseBookIndex(books.value_or(""), false);
    auto more = dnd::parseBookIndex(adventures.value_or(""), true);
    all.insert(all.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    s.books = dnd::sortBooks(std::move(all));
    refreshDownloaded(s);
}

const dnd::BookInfo* findBook(const BooksState& s, const std::string& id) {
    for (const auto& b : s.books)
        if (dnd::equalsIgnoreCase(b.id, id)) return &b;
    return nullptr;
}

// Each frame: the index (downloaded once when missing) and a finished job.
void tick(BooksState& s) {
    FiveToolsStore& five = fiveTools();
    five.ensureLoaded();
    if (s.indexFor != five.generation) {
        loadIndex(s);
        if (s.book && !findBook(s, s.openId)) {
            s.book.reset();
            s.openId.clear();
        }
    }
    if (s.indexMissing && !s.job && s.error.empty()) startJob(s, "index", {"books.json", "adventures.json"}, false);
    // Screenshots render too fast for a background job: wait for it.
    if (s.job && IsScreenshotMode())
        while (!s.job->done.load()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (!s.job || !s.job->done.load()) return;
    const auto job = std::move(s.job);
    s.job.reset();
    if (s.jobFor == "index" || s.jobFor == s.openId) s.error = job->error;
    if (s.jobFor == "index") {
        loadIndex(s);
    } else if (job->result && s.jobFor == s.openId) {
        s.book = job->result;
        s.downloaded.insert(s.openId);
        s.chapter = std::clamp(s.chapter, 0, static_cast<int>(s.book->book.chapters.size()) - 1);
        s.hitsFor.clear();
        if (!s.targetHeader.empty()) {
            const int at = dnd::findHeaderBlock(s.book->blocks[static_cast<std::size_t>(s.chapter)], s.targetHeader);
            s.target = std::max(0, at);
            s.targetFrames = 4;
            s.flashBlock = at;
            s.flashUntil = ImGui::GetTime() + 1.5;
            s.targetHeader.clear();
        }
    }
    // Another book was opened while this one downloaded: fetch that one now.
    if (!s.openId.empty() && !s.book && s.jobFor != s.openId)
        if (const dnd::BookInfo* info = findBook(s, s.openId)) startJob(s, info->id, {info->filePath()}, true);
}

// Opens a book at a chapter, and at a heading or block in it (downloading the text if needed).
void openBook(BooksState& s, const std::string& id, int chapter, int block, const std::string& header) {
    const dnd::BookInfo* info = findBook(s, id);
    if (!info) return;
    s.chapter = std::max(0, chapter);
    s.target = -1;
    s.targetFrames = 0;
    s.targetHeader.clear();
    s.topBlock = 0;
    if (s.openId != info->id || !s.book) {
        s.openId = info->id;
        s.book.reset();
        s.bookQuery.clear();
        s.hits.clear();
        s.hitsFor.clear();
        s.error.clear();
        s.targetHeader = header;
        s.target = std::max(0, block); // a heading is looked up once the text is here
        s.targetFrames = 4;
        if (!s.job) startJob(s, info->id, {info->filePath()}, true);
        return;
    }
    s.chapter = std::clamp(s.chapter, 0, static_cast<int>(s.book->book.chapters.size()) - 1);
    const auto& blocks = s.book->blocks[static_cast<std::size_t>(s.chapter)];
    const int at = block >= 0 ? block : dnd::findHeaderBlock(blocks, header);
    s.target = std::max(0, at); // no heading: the chapter's top
    s.targetFrames = 4;
    if (at >= 0 && block < 0) {
        s.flashBlock = at;
        s.flashUntil = ImGui::GetTime() + 1.5;
    }
}

void bookTooltip(const dnd::BookInfo& b, bool downloaded) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
    ui::BeginContainedTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
    ImGui::TextUnformatted(b.name.c_str());
    std::string line = b.id;
    if (b.year()) line += ", " + std::to_string(b.year());
    if (!b.author.empty()) line += ", " + b.author;
    ImGui::TextColored(palette().textMuted, "%s", line.c_str());
    if (b.adventure && (b.levelStart || !b.storyline.empty())) {
        std::string about;
        if (b.levelStart)
            about = b.levelStart == b.levelEnd || !b.levelEnd
                        ? "Level " + std::to_string(b.levelStart)
                        : "Levels " + std::to_string(b.levelStart) + "-" + std::to_string(b.levelEnd);
        if (!b.storyline.empty()) about += (about.empty() ? "" : ", ") + b.storyline;
        ImGui::TextColored(palette().textMuted, "%s", about.c_str());
    }
    ImGui::TextColored(palette().textMuted, "%s", downloaded ? "Downloaded" : "Downloads the first time you open it");
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// A list row: the name cut to fit, the source code on the right.
bool bookRow(const BooksState& s, const dnd::BookInfo& b, bool selected) {
    const Palette& p = palette();
    const bool downloaded = s.downloaded.count(b.id) > 0;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushID(b.id.c_str());
    const bool clicked = ImGui::Selectable("##book", selected);
    bookTooltip(b, downloaded);
    const std::string code = (downloaded ? "" : ICON_FA_CLOUD_ARROW_DOWN " ") + b.id;
    const float codeWidth = ImGui::CalcTextSize(code.c_str()).x;
    const float right = ImGui::GetItemRectMax().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ui::DrawFittedText(dl, start, right - codeWidth - ImGui::GetStyle().ItemSpacing.x, ImGui::GetColorU32(p.text),
                       b.name.c_str());
    dl->AddText(ImVec2(right - codeWidth, start.y), ImGui::GetColorU32(p.textMuted), code.c_str());
    ImGui::PopID();
    return clicked;
}

void drawBookList(BooksState& s) {
    const Palette& p = palette();
    ui::SearchBox("##book_search", s.query, "Search books, chapters and sections");
    if (s.books.empty()) {
        if (s.job)
            ui::WrapText(p.textMuted, "Getting the list of books...");
        else
            ui::WrapText(p.warning, s.error.empty() ? "No books found." : "The list of books: " + s.error);
        if (!s.job && ImGui::Button(ICON_FA_ROTATE "  Try again")) {
            s.error.clear();
            startJob(s, "index", {"books.json", "adventures.json"}, false);
        }
        return;
    }
    const std::string query = dnd::trim(s.query);
    ui::BeginPanel("##books", ImVec2(0, 0));
    if (!query.empty()) {
        const auto hits = dnd::searchBookIndex(s.books, query);
        if (hits.empty()) ui::WrapText(p.textMuted, "Nothing matches.");
        for (std::size_t i = 0; i < hits.size(); ++i) {
            const auto& h = hits[i];
            const auto& b = s.books[h.book];
            ImGui::PushID(static_cast<int>(i));
            if (h.chapter < 0) {
                if (bookRow(s, b, false)) openBook(s, b.id, 0, -1, "");
            } else {
                const auto& ch = b.contents[static_cast<std::size_t>(h.chapter)];
                const std::string where = b.id + " \xe2\x80\xba " + dnd::chapterTitle(ch); // "XPHB > Chapter 1: ..."
                const std::string label = (h.header.empty() ? dnd::chapterTitle(ch) : h.header) + "##hit";
                if (ui::FitSelectable(label)) openBook(s, b.id, h.chapter, -1, h.header);
                if (!h.header.empty()) {
                    ImGui::Indent();
                    ui::FitTextColored(p.textMuted, where);
                    ImGui::Unindent();
                }
            }
            ImGui::PopID();
        }
        ui::EndPanel();
        return;
    }
    std::string group;
    bool open = false;
    for (const auto& b : s.books) {
        const std::string label = b.groupLabel();
        if (label != group) {
            group = label;
            const bool wasOpen = s.openGroups.count(group) > 0;
            ImGui::SetNextItemOpen(wasOpen);
            open = ImGui::TreeNodeEx(group.c_str(),
                                     ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen);
            if (open != wasOpen) {
                if (open)
                    s.openGroups.insert(group);
                else
                    s.openGroups.erase(group);
            }
        }
        if (open && bookRow(s, b, b.id == s.openId)) openBook(s, b.id, 0, -1, "");
    }
    ui::EndPanel();
}

void drawContents(BooksState& s, const dnd::BookInfo& info) {
    const Palette& p = palette();
    if (ui::IconButton(ICON_FA_ARROW_LEFT, "All books")) {
        s.openId.clear();
        s.book.reset();
        return;
    }
    ImGui::SameLine();
    {
        ScopedFont font(fonts().heading, 1.05f);
        ImGui::AlignTextToFramePadding();
        ui::FitText(info.name);
    }
    ui::SearchBox("##in_book_search", s.bookQuery, "Search this book");
    const std::string query = dnd::trim(s.bookQuery);
    ui::BeginPanel("##contents", ImVec2(0, 0));
    if (!s.book) {
        // Not downloaded yet: the index's chapters, greyed.
        ui::WrapText(p.textMuted, s.job ? "Downloading the book..." : "The book isn't downloaded.");
        for (const auto& ch : info.contents) ui::FitTextColored(p.textMuted, dnd::chapterTitle(ch));
        ui::EndPanel();
        return;
    }
    if (!query.empty()) {
        if (s.hitsFor != query) {
            s.hits = dnd::searchBook(s.book->book, query);
            s.hitsFor = query;
        }
        ImGui::TextColored(p.textMuted, "%zu%s results", s.hits.size(), s.hits.size() >= 200 ? "+" : "");
        for (std::size_t i = 0; i < s.hits.size(); ++i) {
            const auto& h = s.hits[i];
            ImGui::PushID(static_cast<int>(i));
            const auto& chapter = s.book->book.chapters[static_cast<std::size_t>(h.chapter)];
            const std::string title = h.section.empty() ? dnd::monsterPlainText(chapter.name) : h.section;
            // The title and the words around the match, clickable as one row.
            ImGui::BeginGroup();
            ui::FitText(title);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(p.textMuted, "%s", h.snippet.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::GetWindowDrawList()->AddRectFilled(
                    ImVec2(ImGui::GetItemRectMin().x - 2, ImGui::GetItemRectMin().y - 1),
                    ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x,
                           ImGui::GetItemRectMax().y + 1),
                    ImGui::GetColorU32(ui::WithAlpha(p.accent, 0.12f)), 3.0f);
            }
            if (ImGui::IsItemClicked()) {
                s.chapter = h.chapter;
                s.target = h.block;
                s.targetFrames = 4;
                s.flashBlock = h.block;
                s.flashUntil = ImGui::GetTime() + 1.5;
            }
            ImGui::PopID();
        }
        ui::EndPanel();
        return;
    }
    for (std::size_t c = 0; c < s.book->book.chapters.size(); ++c) {
        ImGui::PushID(static_cast<int>(c));
        const bool current = static_cast<int>(c) == s.chapter;
        const std::string name = dnd::monsterPlainText(s.book->book.chapters[c].name);
        ImGui::SetNextItemOpen(current);
        const bool open = ImGui::TreeNodeEx("##chapter", ImGuiTreeNodeFlags_SpanAvailWidth |
                                                             (current ? ImGuiTreeNodeFlags_Selected : 0));
        if (ImGui::IsItemClicked() && !current) {
            s.chapter = static_cast<int>(c);
            s.target = 0;
            s.targetFrames = 2;
        }
        ImGui::SameLine();
        ui::FitText(name);
        if (open) {
            const auto& blocks = s.book->blocks[c];
            for (std::size_t i = 0; i < blocks.size(); ++i) {
                if (!blocks[i].header || blocks[i].depth > 1) continue;
                ImGui::PushID(static_cast<int>(i));
                if (blocks[i].depth > 0) ImGui::Indent();
                if (ui::FitSelectable(dnd::monsterPlainText(blocks[i].node->name) + "##h")) {
                    s.target = static_cast<int>(i);
                    s.targetFrames = 4;
                    s.flashBlock = static_cast<int>(i);
                    s.flashUntil = ImGui::GetTime() + 1.5;
                }
                if (blocks[i].depth > 0) ImGui::Unindent();
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ui::EndPanel();
}

// A rough height for a block not drawn yet, so the scrollbar is about right.
float estimateHeight(const LoadedBook& book, int chapter, std::size_t i, float width) {
    const auto& b = book.blocks[static_cast<std::size_t>(chapter)][i];
    const float line = ImGui::GetTextLineHeightWithSpacing();
    if (b.header) return line * 2.0f;
    if (b.node->kind == dnd::EntryNode::Kind::Table) return line * 1.3f * static_cast<float>(b.node->rows.size() + 2);
    if (b.node->meta.find("statblock") != std::string::npos) return line * 14.0f;
    const float charsPerLine = std::max(20.0f, width / (ImGui::GetFontSize() * 0.5f));
    const float chars = static_cast<float>(book.textLength[static_cast<std::size_t>(chapter)][i]);
    return line * (std::ceil(chars / charsPerLine) + 0.5f);
}

// A stat block printed in the book: the entry's card in a frame (or the link when it isn't in the data).
void drawStatBlock(ToolContext& ctx, const dnd::EntryNode& node, const std::string& who) {
    const auto segments = dnd::monsterTextSegments(node.text);
    const std::string link = segments.empty() ? "" : segments.front().link;
    const auto parsed = parseReferenceLink(link);
    const dnd::ReferenceData* data = LoadedReference();
    const dnd::RefEntry* entry = parsed && data ? data->find(parsed->kind, parsed->name, parsed->source) : nullptr;
    const dnd::Monster* monster =
        parsed && parsed->kind == dnd::RefKind::Monster ? FindMonster(parsed->name + "|" + parsed->source) : nullptr;
    if (!entry && !monster) {
        DrawTaggedText(ctx, node.text, who);
        return;
    }
    ui::BeginCard("##statblock");
    if (monster)
        DrawMonsterCard(ctx, *monster, monster->name);
    else
        DrawReferenceEntry(ctx, *entry);
    ui::EndCard();
    ImGui::Spacing();
}

void drawBlock(ToolContext& ctx, const dnd::BookBlock& b, const std::string& who) {
    const Palette& p = palette();
    if (b.header) {
        ImGui::Spacing();
        const float scale = b.depth == 0 ? 1.35f : b.depth == 1 ? 1.15f : 1.0f;
        ScopedFont font(b.depth <= 1 ? fonts().heading : (fonts().bold ? fonts().bold : fonts().ui), scale);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(b.depth == 0 ? p.accent : p.text, "%s", dnd::monsterPlainText(b.node->name).c_str());
        ImGui::PopTextWrapPos();
        if (b.depth == 0) ImGui::Separator();
        return;
    }
    if (b.node->kind == dnd::EntryNode::Kind::Paragraph && b.node->meta.find("statblock") != std::string::npos) {
        drawStatBlock(ctx, *b.node, who);
        return;
    }
    DrawEntryNode(ctx, *b.node, who, b.depth + 1);
}

void drawChapterNav(BooksState& s, const char* id) {
    const int count = static_cast<int>(s.book->book.chapters.size());
    ImGui::PushID(id);
    ImGui::BeginDisabled(s.chapter <= 0);
    if (ImGui::Button(ICON_FA_CHEVRON_LEFT "  Previous")) {
        --s.chapter;
        s.target = 0;
        s.targetFrames = 2;
    }
    ImGui::EndDisabled();
    if (s.chapter > 0)
        ui::Tooltip(dnd::monsterPlainText(s.book->book.chapters[static_cast<std::size_t>(s.chapter - 1)].name).c_str());
    ImGui::SameLine();
    ui::BeginRightAligned("next");
    ImGui::BeginDisabled(s.chapter + 1 >= count);
    if (ImGui::Button("Next  " ICON_FA_CHEVRON_RIGHT)) {
        ++s.chapter;
        s.target = 0;
        s.targetFrames = 2;
    }
    ImGui::EndDisabled();
    if (s.chapter + 1 < count)
        ui::Tooltip(dnd::monsterPlainText(s.book->book.chapters[static_cast<std::size_t>(s.chapter + 1)].name).c_str());
    ui::EndRightAligned();
    ImGui::PopID();
}

} // namespace

std::optional<BookMark> CurrentBookMark() {
    const BooksState& s = state();
    if (s.openId.empty()) return std::nullopt;
    BookMark mark;
    mark.id = s.openId;
    mark.chapter = s.chapter;
    mark.block = s.book ? (s.target >= 0 ? s.target : s.topBlock) : -1;
    mark.header = s.targetHeader;
    return mark;
}

void OpenBookMark(const BookMark& mark) {
    BooksState& s = state();
    tick(s);
    openBook(s, mark.id, mark.chapter, mark.block, mark.header);
}

void DrawBooksPanel(ToolContext&) {
    BooksState& s = state();
    tick(s);
    const dnd::BookInfo* info = s.openId.empty() ? nullptr : findBook(s, s.openId);
    if (info)
        drawContents(s, *info);
    else
        drawBookList(s);
}

void DrawBookReader(ToolContext& ctx) {
    BooksState& s = state();
    tick(s);
    const Palette& p = palette();
    const dnd::BookInfo* info = s.openId.empty() ? nullptr : findBook(s, s.openId);
    if (!info) {
        ui::EmptyState(ICON_FA_BOOK, "Pick a book to read. Its text downloads the first time you open it.");
        return;
    }
    if (!s.book) {
        if (s.job) {
            ui::EmptyState(ICON_FA_HOURGLASS_HALF, ("Downloading " + info->name + "...").c_str());
        } else if (ui::EmptyState(ICON_FA_TRIANGLE_EXCLAMATION,
                                  (info->name + ": " + (s.error.empty() ? "not downloaded" : s.error)).c_str(),
                                  ICON_FA_ROTATE "  Try again")) {
            openBook(s, info->id, s.chapter, -1, "");
        }
        return;
    }
    LoadedBook& book = *s.book;
    s.chapter = std::clamp(s.chapter, 0, static_cast<int>(book.book.chapters.size()) - 1);
    const auto chapter = static_cast<std::size_t>(s.chapter);
    drawChapterNav(s, "top");
    ImGui::Separator();

    ImGui::BeginChild("##book_text", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
    ImGui::PushID(s.chapter);
    const float width = ImGui::GetContentRegionAvail().x;
    if (std::abs(width - book.measuredAt) > 1.0f) {
        for (auto& h : book.heights) std::fill(h.begin(), h.end(), 0.0f);
        book.measuredAt = width;
    }
    {
        ScopedFont font(fonts().heading, 1.6f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.accent, "%s", dnd::monsterPlainText(book.book.chapters[chapter].name).c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Separator();
    const auto& blocks = book.blocks[chapter];
    auto& heights = book.heights[chapter];
    const float scrollY = ImGui::GetScrollY();
    const float viewH = ImGui::GetWindowHeight();
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    const bool scrolling = s.target >= 0 && s.targetFrames > 0;
    if (scrolling && s.target >= static_cast<int>(blocks.size())) s.target = static_cast<int>(blocks.size()) - 1;
    float targetY = -1.0f;
    s.topBlock = 0;
    bool topFound = false;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const float top = ImGui::GetCursorPosY();
        const float h = heights[i] > 0.0f ? heights[i] : estimateHeight(book, s.chapter, i, width);
        const bool isTarget = scrolling && static_cast<int>(i) == s.target;
        if (isTarget) targetY = top;
        if (!topFound && top + h > scrollY) {
            s.topBlock = static_cast<int>(i);
            topFound = true;
        }
        const bool visible = top + h >= scrollY - viewH * 0.5f && top <= scrollY + viewH * 1.5f;
        if (!visible && !isTarget) {
            ImGui::Dummy(ImVec2(1.0f, std::max(0.0f, h - spacing)));
            continue;
        }
        const ImVec2 screenTop = ImGui::GetCursorScreenPos();
        ImGui::PushID(static_cast<int>(i));
        drawBlock(ctx, blocks[i], info->name);
        ImGui::PopID();
        heights[i] = std::max(1.0f, ImGui::GetCursorPosY() - top);
        if (static_cast<int>(i) == s.flashBlock && ImGui::GetTime() < s.flashUntil) {
            const float a = static_cast<float>((s.flashUntil - ImGui::GetTime()) / 1.5) * 0.25f;
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(screenTop.x - 4, screenTop.y - 2),
                ImVec2(screenTop.x + width + 4, screenTop.y + heights[i] - spacing + 2),
                ImGui::GetColorU32(ui::WithAlpha(p.accent, a)), 4.0f);
        }
    }
    ImGui::Spacing();
    ImGui::PopID();
    drawChapterNav(s, "bottom");
    if (scrolling) {
        ImGui::SetScrollY(s.target == 0 ? 0.0f : std::max(0.0f, targetY - spacing));
        if (--s.targetFrames <= 0) s.target = -1;
    }
    ImGui::EndChild();
}

} // namespace MyApp
