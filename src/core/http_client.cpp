#include "core/http_client.h"

#include "core/process.h"
#include "core/storage.h"

#include <cstdlib>
#include <filesystem>
#include <random>
#include <sstream>

namespace dnd {

namespace fs = std::filesystem;

int httpStatusFromHeaders(const std::string& headers) {
    int status = 0;
    std::istringstream in(headers);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("HTTP/", 0) == 0) {
            const auto space = line.find(' ');
            if (space != std::string::npos) status = std::atoi(line.c_str() + space + 1);
        }
    return status;
}

HttpResult httpRequest(const HttpRequest& request) {
    HttpResult result;
    std::error_code ec;
    static std::mt19937_64 rng{std::random_device{}()};
    const fs::path dir = fs::temp_directory_path(ec) / ("dnd-http-" + std::to_string(rng()));
    if (ec || !fs::create_directories(dir, ec)) {
        result.error = "couldn't make a temporary folder";
        return result;
    }
    fs::permissions(dir, fs::perms::owner_all, ec); // the token is in there for a moment
    const auto path = [&dir](const char* name) { return (dir / name).u8string(); };
    std::string headers;
    for (const auto& h : request.headers) headers += h + "\n";
    writeFileAtomic(path("headers"), headers);
    std::vector<std::string> args = {"curl",
                                     "-s",
                                     "-X",
                                     request.method,
                                     "--max-time",
                                     std::to_string(request.timeoutSeconds),
                                     "--connect-timeout",
                                     "20",
                                     "-H",
                                     "@" + path("headers"),
                                     "-D",
                                     path("response-headers"),
                                     "-o",
                                     path("response")};
    if (!request.form.empty()) {
        for (std::size_t i = 0; i < request.form.size(); ++i) {
            const HttpFormPart& part = request.form[i];
            const std::string file = path(("part" + std::to_string(i)).c_str());
            writeFileAtomic(file, part.content);
            std::string spec = part.name + "=" + (part.fileName.empty() ? "<" : "@") + "\"" + file + "\"";
            if (!part.fileName.empty()) spec += ";filename=" + part.fileName;
            if (!part.contentType.empty()) spec += ";type=" + part.contentType;
            args.insert(args.end(), {"-F", spec});
        }
    } else if (!request.body.empty()) {
        writeFileAtomic(path("body"), request.body);
        args.insert(args.end(), {"--data-binary", "@" + path("body")});
    }
    args.push_back(request.url);
    const int code = runProcess(args);
    result.status = httpStatusFromHeaders(readFile(path("response-headers")).value_or(""));
    result.body = readFile(path("response")).value_or("");
    if (code == 127 || code == -1)
        result.error = "curl was not found (it is needed to reach the internet)";
    else if (code == 6 || code == 7)
        result.error = "no connection to " + request.url.substr(0, request.url.find('/', 8));
    else if (code == 28)
        result.error = "timed out";
    else if (code != 0)
        result.error = "curl failed (exit code " + std::to_string(code) + ")";
    fs::remove_all(dir, ec);
    return result;
}

} // namespace dnd
