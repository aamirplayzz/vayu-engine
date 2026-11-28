#pragma once
// Read-only access to the files packed into the APK (the Gradle project's assets/ folder).
#include "vayu/core/FileSystem.h"

#include <android/asset_manager.h>

namespace vayu {

class AndroidFileSystem final : public IFileSystem {
public:
    /// `assets` belongs to the activity and must outlive this object.
    explicit AndroidFileSystem(AAssetManager* assets) : assets_(assets) {}

    bool exists(const std::string& path) const override;
    bool readFile(const std::string& path, std::vector<u8>& out) const override;

private:
    AAssetManager* assets_;
};

}  // namespace vayu
