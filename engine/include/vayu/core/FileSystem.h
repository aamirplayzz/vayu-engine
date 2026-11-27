#pragma once
// Read-only virtual file system used for all asset access. Platforms plug in their own
// back end (APK assets on Android, a directory on desktop, memory in tests).
#include "vayu/core/Types.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace vayu {

/// Collapses ".", ".." and repeated separators, converts '\\' to '/' and strips a leading '/'.
/// Returns an empty string for an empty path or one that would escape the root ("../x").
std::string normalizePath(const std::string& path);

class IFileSystem {
public:
    virtual ~IFileSystem() = default;
    virtual bool exists(const std::string& path) const = 0;
    virtual bool readFile(const std::string& path, std::vector<u8>& out) const = 0;
};

bool readTextFile(const IFileSystem& fs, const std::string& path, std::string& out);

/// Files below a root directory on disk. Paths that try to leave the root are rejected.
class DiskFileSystem final : public IFileSystem {
public:
    explicit DiskFileSystem(std::string rootDirectory);
    bool exists(const std::string& path) const override;
    bool readFile(const std::string& path, std::vector<u8>& out) const override;
    /// Creates parent directories as needed. Used for save games and screenshots.
    bool writeFile(const std::string& path, const void* data, usize size) const;
    const std::string& root() const { return root_; }

private:
    std::string root_;
};

class MemoryFileSystem final : public IFileSystem {
public:
    void addFile(const std::string& path, std::vector<u8> data);
    void addText(const std::string& path, const std::string& text);
    bool exists(const std::string& path) const override;
    bool readFile(const std::string& path, std::vector<u8>& out) const override;

private:
    std::map<std::string, std::vector<u8>> files_;
};

/// Union of several file systems. Later mounts take priority over earlier ones.
class VirtualFileSystem final : public IFileSystem {
public:
    void mount(std::shared_ptr<IFileSystem> fs);
    bool exists(const std::string& path) const override;
    bool readFile(const std::string& path, std::vector<u8>& out) const override;

private:
    std::vector<std::shared_ptr<IFileSystem>> mounts_;
};

}  // namespace vayu
