#pragma once

#include <map>
#include <string>

namespace dnd {

// Absolute path to a file under the project's assets/ directory.
std::string assetPath(const std::string& relative);

// Minimal "key=value" config file. Lines starting with '#' are comments.
class Config {
public:
    bool load(const std::string& path);
    bool save(const std::string& path) const;

    std::string get(const std::string& key, const std::string& fallback = "") const;
    void set(const std::string& key, const std::string& value);

    const std::map<std::string, std::string>& values() const { return values_; }

private:
    std::map<std::string, std::string> values_;
};

} // namespace dnd
