#include "test_framework.h"

#include "core/log.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

TEST(log_writes_and_rotates) {
    namespace fs = std::filesystem;
    const std::string dir = "test_logs";
    fs::remove_all(dir);
    dnd::log::init(dir + "/app.log", 200);
    dnd::log::info("hello from the test");
    dnd::log::debug("details");
    for (int i = 0; i < 20; ++i) dnd::log::info("filling the log past the rotation size " + std::to_string(i));
    dnd::log::init(""); // closes the file
    std::ifstream in(dir + "/app.log");
    std::stringstream ss;
    ss << in.rdbuf();
    in.close();
    CHECK(ss.str().find("INFO  hello from the test") != std::string::npos);
    CHECK(ss.str().find("DEBUG details") != std::string::npos);
    CHECK(!fs::exists(dir + "/app.log.1")); // no rotation in the middle of a session

    // The next start rotates the oversized log and begins a fresh one.
    dnd::log::init(dir + "/app.log", 200);
    dnd::log::info("new session");
    dnd::log::init("");
    CHECK(fs::exists(dir + "/app.log.1"));
    CHECK(fs::file_size(dir + "/app.log") < 200);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST(log_crash_marker) {
    const std::string marker = "test_running.lock";
    std::remove(marker.c_str());
    CHECK(!dnd::log::beginSession(marker)); // clean start
    // Simulate a crash: the marker is left behind.
    CHECK(dnd::log::beginSession(marker));
    dnd::log::endSession();
    CHECK(!std::filesystem::exists(marker));
}
