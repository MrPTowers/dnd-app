#pragma once

#include <optional>
#include <string>

namespace dnd {

// Players' own sheet backgrounds (#428). The page shrinks the picture (at most 1920 px wide, JPEG) and sends it in a
// "lookUpload" action as a data URL; the app saves it next to the characters as backgrounds/<id>.jpg, where the id is
// "own-" and a hash of the bytes, and the character's look.image becomes that id.
bool isLookUploadAction(const std::string& actionJson);
// The JPEG bytes from the action's "data" (a data URL or plain base64), nullopt unless it's a JPEG of at most
// kMaxOwnBackgroundBytes.
std::optional<std::string> lookUploadJpeg(const std::string& actionJson);
inline constexpr std::size_t kMaxOwnBackgroundBytes = 2 * 1024 * 1024;
std::string ownBackgroundId(const std::string& jpeg); // "own-1a2b3c4d"
bool isOwnBackgroundId(const std::string& id);
std::string ownBackgroundFile(const std::string& id); // relative to the characters folder: "backgrounds/own-....jpg"

std::string base64Encode(const std::string& data);
std::optional<std::string> base64Decode(const std::string& text); // nullopt on a character outside the alphabet

} // namespace dnd
