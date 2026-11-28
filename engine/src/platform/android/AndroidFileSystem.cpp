#include "vayu/platform/AndroidFileSystem.h"

namespace vayu {

bool AndroidFileSystem::exists(const std::string& path) const {
    const std::string clean = normalizePath(path);
    if (!assets_ || clean.empty()) return false;
    AAsset* asset = AAssetManager_open(assets_, clean.c_str(), AASSET_MODE_UNKNOWN);
    if (!asset) return false;
    AAsset_close(asset);
    return true;
}

bool AndroidFileSystem::readFile(const std::string& path, std::vector<u8>& out) const {
    out.clear();
    const std::string clean = normalizePath(path);
    if (!assets_ || clean.empty()) return false;
    AAsset* asset = AAssetManager_open(assets_, clean.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return false;

    const off64_t length = AAsset_getLength64(asset);
    bool ok = length >= 0;
    if (ok) {
        out.resize(static_cast<usize>(length));
        usize done = 0;
        while (done < out.size()) {
            const int got = AAsset_read(asset, out.data() + done, out.size() - done);
            if (got <= 0) break;
            done += static_cast<usize>(got);
        }
        ok = done == out.size();
    }
    AAsset_close(asset);
    if (!ok) out.clear();
    return ok;
}

}  // namespace vayu
