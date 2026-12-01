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
    std::ifstream in(dir + "/app.log");
    std::stringstream ss;
    ss << in.rdbuf();
    CHECK(ss.str().find("INFO  hello from the test") != std::string::npos);
    CHECK(ss.str().find("DEBUG details") != std::string::npos);
    for (int i = 0; i < 20; ++i) dnd::log::info("filling the log to force a rotation " + std::to_string(i));
    CHECK(fs::exists(dir + "/app.log.1"));
    CHECK(fs::file_size(dir + "/app.log") < 400);
    dnd::log::init(""); // back to stderr-only for other tests
    fs::remove_all(dir);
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
