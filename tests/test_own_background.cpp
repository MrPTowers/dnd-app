#include "core/own_background.h"
#include "test_framework.h"

#include <string>

TEST(own_background_base64) {
    CHECK(dnd::base64Encode("Man") == "TWFu" && dnd::base64Encode("Ma") == "TWE=" && dnd::base64Encode("M") == "TQ==");
    CHECK(dnd::base64Decode("TWFu") == std::string("Man") && dnd::base64Decode("TWE=") == std::string("Ma"));
    const std::string bytes("\xff\xd8\x00\x10 binary", 10);
    CHECK(dnd::base64Decode(dnd::base64Encode(bytes)) == bytes);
    CHECK(!dnd::base64Decode("not base64!"));
}

TEST(own_background_upload) {
    const std::string jpeg("\xff\xd8\xff\xe0 a picture", 14);
    const std::string action =
        R"({"op":"lookUpload","data":"data:image/jpeg;base64,)" + dnd::base64Encode(jpeg) + "\"}";
    CHECK(dnd::isLookUploadAction(action) && !dnd::isLookUploadAction(R"({"op":"look"})"));
    CHECK(dnd::lookUploadJpeg(action) == jpeg);
    CHECK(!dnd::lookUploadJpeg(R"({"op":"lookUpload","data":"data:image/png;base64,iVBO"})")); // JPEG only
    CHECK(!dnd::lookUploadJpeg(R"({"op":"lookUpload","data":")" + dnd::base64Encode("GIF89a") + "\"}"));
    const std::string id = dnd::ownBackgroundId(jpeg);
    CHECK(dnd::isOwnBackgroundId(id) && id == dnd::ownBackgroundId(jpeg) && id != dnd::ownBackgroundId("other"));
    CHECK(!dnd::isOwnBackgroundId("tavern") && !dnd::isOwnBackgroundId("own-../x.jpg"));
    CHECK(dnd::ownBackgroundFile(id) == "backgrounds/" + id + ".jpg");
}
