#pragma once

// Runs a program without a console window and waits for it (used to call the system curl).

#include <string>
#include <vector>

namespace dnd {

// args[0] is the program (looked up on PATH). Returns its exit code, or -1 if it couldn't start.
int runProcess(const std::vector<std::string>& args);

// A program running in the background (no console window) until stop() or destruction. On
// Windows it's tied to this app, so it also ends if the app crashes.
class BackgroundProcess {
public:
    BackgroundProcess() = default;
    BackgroundProcess(const BackgroundProcess&) = delete;
    BackgroundProcess& operator=(const BackgroundProcess&) = delete;
    ~BackgroundProcess();
    // False if it couldn't start. With `outputPath`, its output and errors are written to that file.
    bool start(const std::vector<std::string>& args, const std::string& outputPath = "");
    bool running();
    void stop();

private:
#ifdef _WIN32
    void* process_ = nullptr;
    void* job_ = nullptr;
#else
    int pid_ = -1;
#endif
};

// This program's full path ("" if unknown).
std::string executablePath();
// Starts a program that keeps running after this app exits (used to restart after an update).
bool launchDetached(const std::vector<std::string>& args);

// Downloads `url` to `outPath` with curl. Returns "" on success, otherwise an error message.
std::string downloadFile(const std::string& url, const std::string& outPath);

// Windows: replaces this program's inbound firewall rules with one that allows it on every network
// profile (also removing the block rules Windows adds if its first prompt was cancelled). Asks for
// admin rights once and blocks until done, so call it off the UI thread. Returns "" on success,
// otherwise an error message. Other systems: returns an error.
std::string allowThroughFirewall(const std::string& ruleName);

} // namespace dnd
