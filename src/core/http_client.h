#pragma once

// HTTPS requests through the system curl (like downloads in process.h), for web APIs. Headers and
// bodies go through temporary files, so secrets never appear on a command line.

#include <string>
#include <vector>

namespace dnd {

struct HttpFormPart {
    std::string name;
    std::string content;     // the part's data
    std::string contentType; // "application/json"
    std::string fileName;    // "" = a plain field, else sent as a file with this name
};

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    std::vector<std::string> headers; // "Authorization: Bearer ..."
    std::string body;                 // sent when not empty (and there are no form parts)
    std::vector<HttpFormPart> form;   // multipart/form-data parts
    int timeoutSeconds = 30;
};

struct HttpResult {
    int status = 0;    // HTTP status, 0 when there was no answer
    std::string body;  // the answer
    std::string error; // "" or why there was no answer
};

HttpResult httpRequest(const HttpRequest& request);

// The status of the last response in a curl header dump (after redirects or "100 Continue"), 0 if none.
int httpStatusFromHeaders(const std::string& headers);

} // namespace dnd
