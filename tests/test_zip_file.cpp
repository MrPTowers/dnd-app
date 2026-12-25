#include "test_framework.h"

#include "core/process.h"
#include "core/storage.h"
#include "core/zip_file.h"

#include <filesystem>

namespace fs = std::filesystem;

TEST(zip_round_trip) {
    std::string words, noise;
    for (int i = 0; i < 20000; ++i) words += "The tide turns " + std::to_string(i % 97) + "\n";
    unsigned v = 7;
    for (int i = 0; i < 300000; ++i) noise += static_cast<char>((v = v * 1664525 + 1013904223) >> 24);
    {
        dnd::ZipWriter w("test_zip.zip");
        CHECK(w.add("Vault/Sagar/Bellón.md", words) && w.add("empty.txt", "") && w.add("a.png", noise));
        CHECK(w.add("noise.bin", noise) && w.finish());
    }
    CHECK(!fs::exists("test_zip.zip.part"));
    std::string error;
    const auto zip = dnd::ZipReader::open("test_zip.zip", &error);
    CHECK(zip.has_value() && zip->entries().size() == 4);
    CHECK(zip->read(*zip->find("Vault/Sagar/Bellón.md")) == words);
    CHECK(zip->read(*zip->find("empty.txt")) == "");
    CHECK(zip->read(*zip->find("a.png")) == noise && zip->read(*zip->find("noise.bin")) == noise);
    CHECK(zip->find("Vault/Sagar/Bellón.md")->packed < words.size() / 4);
    CHECK(!zip->find("missing"));
    CHECK(dnd::crc32("123456789") == 0xcbf43926U);
}

TEST(zip_refuses_damage) {
    std::string words;
    for (int i = 0; i < 500; ++i) words += "Line " + std::to_string(i * 7919) + "\n";
    {
        dnd::ZipWriter w("test_zip_bad.zip");
        CHECK(w.add("note.txt", words) && w.finish());
    }
    std::string bytes = *dnd::readFile("test_zip_bad.zip");
    std::string error;
    dnd::writeFileAtomic("test_zip_cut.zip", bytes.substr(0, bytes.size() - 30));
    CHECK(!dnd::ZipReader::open("test_zip_cut.zip", &error) && !error.empty());
    bytes[500] = static_cast<char>(bytes[500] ^ 0x55); // inside the packed text
    dnd::writeFileAtomic("test_zip_bad.zip", bytes);
    const auto zip = dnd::ZipReader::open("test_zip_bad.zip");
    CHECK(zip && !zip->read(zip->entries().front()));
    CHECK(!dnd::ZipReader::open("no such.zip", &error));
    { // given up halfway: nothing is left
        dnd::ZipWriter w("test_zip_half.zip");
        w.add("a", "b");
    }
    CHECK(!fs::exists("test_zip_half.zip") && !fs::exists("test_zip_half.zip.part"));
    CHECK(!dnd::ZipWriter("no such folder/x.zip").error().empty());
}
