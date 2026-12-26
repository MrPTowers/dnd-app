#include "core/zip_file.h"

#include "core/clock.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <limits>

// stb's zlib, both ways (static: other files have their own copies).
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;

namespace dnd {

namespace {

constexpr std::uint32_t kLocal = 0x04034b50, kCentral = 0x02014b50, kEnd = 0x06054b50;
constexpr std::uint16_t kUtf8 = 0x0800, kDeflate = 8;
constexpr std::size_t kLargestFile = static_cast<std::size_t>(std::numeric_limits<int>::max());

void put16(std::string& out, std::uint32_t v) {
    out += static_cast<char>(v & 255);
    out += static_cast<char>(v >> 8 & 255);
}
void put32(std::string& out, std::uint32_t v) {
    put16(out, v & 0xffff);
    put16(out, v >> 16);
}
std::uint16_t get16(const std::string& s, std::size_t at) {
    return static_cast<std::uint16_t>(static_cast<unsigned char>(s[at]) | static_cast<unsigned char>(s[at + 1]) << 8);
}
std::uint32_t get32(const std::string& s, std::size_t at) {
    return get16(s, at) | static_cast<std::uint32_t>(get16(s, at + 2)) << 16;
}

// Pictures and sound are packed already: trying again only costs time.
bool worthPacking(const std::string& name) {
    std::string ext = fs::u8path(name).extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    for (const char* packed :
         {".png", ".jpg", ".jpeg", ".webp", ".gif", ".mp3", ".ogg", ".flac", ".m4a", ".mp4", ".zip"})
        if (ext == packed) return false;
    return true;
}

std::string deflated(const std::string& data) {
    int size = 0;
    // stb only reads the data; its parameter just isn't const.
    unsigned char* z = stbi_zlib_compress(reinterpret_cast<unsigned char*>(const_cast<char*>(data.data())),
                                          static_cast<int>(data.size()), &size, 8);
    std::string out;
    // Without zlib's two bytes in front and its checksum at the end: a zip holds bare deflate.
    if (z && size > 6) out.assign(reinterpret_cast<char*>(z) + 2, static_cast<std::size_t>(size - 6));
    std::free(z);
    return out;
}

} // namespace

std::uint32_t crc32(const std::string& data) {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320U ^ c >> 1 : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xffffffffU;
    for (const char ch : data) c = table[(c ^ static_cast<unsigned char>(ch)) & 255] ^ c >> 8;
    return c ^ 0xffffffffU;
}

ZipWriter::ZipWriter(const std::string& path) : path_(path), temp_(path + ".part") {
    const std::tm t = localTime(std::time(nullptr));
    time_ = static_cast<std::uint16_t>(t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec / 2);
    date_ = static_cast<std::uint16_t>(std::max(0, t.tm_year - 80) << 9 | (t.tm_mon + 1) << 5 | t.tm_mday);
    out_.open(fs::u8path(temp_), std::ios::binary | std::ios::trunc);
    if (!out_) fail("Couldn't write to " + path_);
}

ZipWriter::~ZipWriter() {
    if (temp_.empty()) return;
    out_.close();
    std::error_code ec;
    fs::remove(fs::u8path(temp_), ec);
}

bool ZipWriter::fail(const std::string& why) {
    if (error_.empty()) error_ = why;
    return false;
}

bool ZipWriter::add(const std::string& name, const std::string& data) {
    if (!error_.empty()) return false;
    if (data.size() > kLargestFile) return fail(name + " is over 2 GB, more than an export can hold");
    if (entries_.size() >= 0xffff) return fail("More than 65,535 files, more than an export can hold");
    Entry e;
    e.name = name;
    e.crc = crc32(data);
    e.size = static_cast<std::uint32_t>(data.size());
    e.at = static_cast<std::uint32_t>(at_);
    std::string packed;
    if (data.size() > 64 && worthPacking(name)) packed = deflated(data);
    if (!packed.empty() && packed.size() < data.size()) e.method = kDeflate;
    const std::string& body = e.method == kDeflate ? packed : data;
    e.packed = static_cast<std::uint32_t>(body.size());
    std::string head;
    put32(head, kLocal);
    for (const std::uint32_t v : {20U, static_cast<unsigned>(kUtf8), static_cast<unsigned>(e.method),
                                  static_cast<unsigned>(time_), static_cast<unsigned>(date_)})
        put16(head, v);
    for (const std::uint32_t v : {e.crc, e.packed, e.size}) put32(head, v);
    put16(head, static_cast<std::uint32_t>(name.size()));
    put16(head, 0);
    head += name;
    // Room for the list at the end too.
    if (at_ + head.size() + body.size() + (entries_.size() + 1) * 400 > 0xffffffffULL)
        return fail("Over 4 GB, more than an export can hold");
    out_ << head;
    out_.write(body.data(), static_cast<std::streamsize>(body.size()));
    if (!out_) return fail("Couldn't write to " + path_ + " (is the disk full?)");
    at_ += head.size() + body.size();
    entries_.push_back(std::move(e));
    return true;
}

bool ZipWriter::finish() {
    if (!error_.empty()) return false;
    std::string list;
    for (const Entry& e : entries_) {
        put32(list, kCentral);
        for (const std::uint32_t v : {20U, 20U, static_cast<unsigned>(kUtf8), static_cast<unsigned>(e.method),
                                      static_cast<unsigned>(time_), static_cast<unsigned>(date_)})
            put16(list, v);
        for (const std::uint32_t v : {e.crc, e.packed, e.size}) put32(list, v);
        put16(list, static_cast<std::uint32_t>(e.name.size()));
        for (int i = 0; i < 4; ++i) put16(list, 0); // extra, comment, disk, internal attributes
        put32(list, 0);
        put32(list, e.at);
        list += e.name;
    }
    if (at_ + list.size() > 0xffffffffULL) return fail("Over 4 GB, more than an export can hold");
    const auto count = static_cast<std::uint32_t>(entries_.size()), size = static_cast<std::uint32_t>(list.size());
    put32(list, kEnd);
    for (const std::uint32_t v : {0U, 0U, count, count}) put16(list, v);
    put32(list, size);
    put32(list, static_cast<std::uint32_t>(at_));
    put16(list, 0);
    out_ << list;
    out_.close();
    if (!out_) return fail("Couldn't write to " + path_ + " (is the disk full?)");
    std::error_code ec;
    fs::rename(fs::u8path(temp_), fs::u8path(path_), ec);
    if (ec) return fail("Couldn't write to " + path_);
    temp_.clear();
    return true;
}

std::optional<ZipReader> ZipReader::open(const std::string& path, std::string* error) {
    const auto no = [&](const char* why) {
        if (error) *error = why;
        return std::nullopt;
    };
    std::ifstream in(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!in) return no("Couldn't open the file.");
    const auto size = static_cast<std::uint64_t>(in.tellg());
    // The end record is last, before a comment of up to 64 KB.
    const std::uint64_t tail = std::min<std::uint64_t>(size, 22 + 0xffff);
    std::string end(static_cast<std::size_t>(tail), '\0');
    in.seekg(static_cast<std::streamoff>(size - tail));
    in.read(end.data(), static_cast<std::streamsize>(tail));
    std::string mark;
    put32(mark, kEnd);
    const auto at = end.rfind(mark);
    if (!in || at == std::string::npos || at + 22 > end.size()) return no("That isn't a zip file, or it's cut off.");
    const std::uint64_t count = get16(end, at + 10), listSize = get32(end, at + 12), listAt = get32(end, at + 16);
    if (listAt + listSize > size) return no("The zip file is damaged.");
    std::string list(static_cast<std::size_t>(listSize), '\0');
    in.seekg(static_cast<std::streamoff>(listAt));
    in.read(list.data(), static_cast<std::streamsize>(listSize));
    if (!in) return no("The zip file is damaged.");
    ZipReader zip;
    zip.path_ = path;
    std::size_t p = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (p + 46 > list.size() || get32(list, p) != kCentral) return no("The zip file is damaged.");
        const std::size_t name = get16(list, p + 28), rest = std::size_t{get16(list, p + 30)} + get16(list, p + 32);
        if (p + 46 + name + rest > list.size()) return no("The zip file is damaged.");
        Entry e;
        if (get16(list, p + 8) & 1) return no("The zip file has a password.");
        e.method = get16(list, p + 10);
        e.crc = get32(list, p + 16);
        e.packed = get32(list, p + 20);
        e.size = get32(list, p + 24);
        e.at = get32(list, p + 42);
        e.name = list.substr(p + 46, name);
        p += 46 + name + rest;
        if (!e.name.empty() && e.name.back() != '/') zip.entries_.push_back(std::move(e));
    }
    return zip;
}

const ZipReader::Entry* ZipReader::find(const std::string& name) const {
    const auto it = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.name == name; });
    return it == entries_.end() ? nullptr : &*it;
}

std::optional<std::string> ZipReader::read(const Entry& e) const {
    std::ifstream in(fs::u8path(path_), std::ios::binary | std::ios::ate);
    if (!in || e.size > kLargestFile || e.packed > kLargestFile) return std::nullopt;
    const auto whole = static_cast<std::uint64_t>(in.tellg());
    std::string head(30, '\0');
    in.seekg(static_cast<std::streamoff>(e.at));
    in.read(head.data(), 30);
    if (!in || get32(head, 0) != kLocal) return std::nullopt;
    const std::uint64_t at = std::uint64_t{e.at} + 30 + get16(head, 26) + get16(head, 28);
    // Deflate packs 1032 to 1 at most: a size beyond that is a lie, not worth the memory.
    if (at + e.packed > whole || e.size > std::uint64_t{e.packed} * 1032 + 64) return std::nullopt;
    std::string body(e.packed, '\0');
    in.seekg(static_cast<std::streamoff>(at));
    in.read(body.data(), static_cast<std::streamsize>(body.size()));
    if (!in) return std::nullopt;
    if (e.method == kDeflate) {
        std::string data(e.size, '\0');
        if (stbi_zlib_decode_noheader_buffer(data.data(), static_cast<int>(e.size), body.data(),
                                             static_cast<int>(body.size())) != static_cast<int>(e.size))
            return std::nullopt;
        body = std::move(data);
    } else if (e.method != 0 || e.packed != e.size)
        return std::nullopt;
    if (crc32(body) != e.crc) return std::nullopt;
    return body;
}

} // namespace dnd
