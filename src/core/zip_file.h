#pragma once

// Zip files, written and read by the app itself (#405): campaign exports. Files are packed with deflate when that makes
// them smaller, names are UTF-8. No encryption and no zip64: an archive and each file in it stay under 4 and 2 GB.

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

std::uint32_t crc32(const std::string& data);

class ZipWriter {
public:
    // Writes to a temporary file next to `path`; finish() puts it in place. Unfinished, nothing is left behind.
    explicit ZipWriter(const std::string& path);
    ~ZipWriter();
    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;

    bool add(const std::string& name, const std::string& data);
    bool finish();
    const std::string& error() const { return error_; } // why add or finish said no

private:
    struct Entry {
        std::string name;
        std::uint32_t crc = 0, packed = 0, size = 0, at = 0;
        std::uint16_t method = 0;
    };
    bool fail(const std::string& why);

    std::string path_, temp_, error_;
    std::ofstream out_;
    std::vector<Entry> entries_;
    std::uint64_t at_ = 0;
    std::uint16_t time_ = 0, date_ = 0;
};

class ZipReader {
public:
    struct Entry {
        std::string name; // '/' separators; folders aren't listed
        std::uint32_t crc = 0, packed = 0, size = 0, at = 0;
        std::uint16_t method = 0;
    };

    static std::optional<ZipReader> open(const std::string& path, std::string* error = nullptr);
    const std::vector<Entry>& entries() const { return entries_; }
    const Entry* find(const std::string& name) const;
    // The file's content, checked against its checksum; nullopt when it's damaged.
    std::optional<std::string> read(const Entry& entry) const;

private:
    std::string path_;
    std::vector<Entry> entries_;
};

} // namespace dnd
