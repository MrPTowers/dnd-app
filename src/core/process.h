#pragma once

// Runs a program without a console window and waits for it (used to call the system curl).

#include <string>
#include <vector>

namespace dnd {

// args[0] is the program (looked up on PATH). Returns its exit code, or -1 if it couldn't start.
int runProcess(const std::vector<std::string>& args);

// Downloads `url` to `outPath` with curl. Returns "" on success, otherwise an error message.
std::string downloadFile(const std::string& url, const std::string& outPath);

} // namespace dnd
