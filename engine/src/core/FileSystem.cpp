#include "vayu/core/FileSystem.h"

#include <filesystem>
#include <fstream>

namespace vayu {

std::string normalizePath(const std::string& path) {
    std::vector<std::string> parts;
    std::string current;

    // Returns false if a ".." tries to climb above the root.
    auto finishSegment = [&]() -> bool {
        if (current.empty() || current == ".") {
            current.clear();
            return true;
        }
        if (current == "..") {
            if (parts.empty()) return false;
            parts.pop_back();
            current.clear();
            return true;
        }
        parts.push_back(current);
        current.clear();
        return true;
    };

    for (const char c : path) {
        if (c == '\0') return {};
        if (c == '/' || c == '\\') {
            if (!finishSegment()) return {};
        } else {
            current.push_back(c);
        }
    }
    if (!finishSegment()) return {};

    std::string out;
    for (usize i = 0; i < parts.size(); ++i) {
        if (i != 0) out += '/';
        out += parts[i];
    }
    return out;
}

bool readTextFile(const IFileSystem& fs, const std::string& path, std::string& out) {
    std::vector<u8> bytes;
    if (!fs.readFile(path, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

// ---------------------------------------------------------------- DiskFileSystem

DiskFileSystem::DiskFileSystem(std::string rootDirectory) : root_(std::move(rootDirectory)) {
    while (root_.size() > 1 && (root_.back() == '/' || root_.back() == '\\')) root_.pop_back();
}

bool DiskFileSystem::exists(const std::string& path) const {
    const std::string normalized = normalizePath(path);
    if (normalized.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(std::filesystem::path(root_) / normalized, ec);
}

bool DiskFileSystem::readFile(const std::string& path, std::vector<u8>& out) const {
    const std::string normalized = normalizePath(path);
    if (normalized.empty()) return false;
    const std::filesystem::path full = std::filesystem::path(root_) / normalized;

    std::error_code ec;
    if (!std::filesystem::is_regular_file(full, ec)) return false;

    std::ifstream file(full, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const std::streamoff size = file.tellg();
    if (size < 0) return false;
    out.resize(static_cast<usize>(size));
    file.seekg(0, std::ios::beg);
    if (size > 0) file.read(reinterpret_cast<char*>(out.data()), size);
    return static_cast<bool>(file);
}

bool DiskFileSystem::writeFile(const std::string& path, const void* data, usize size) const {
    const std::string normalized = normalizePath(path);
    if (normalized.empty()) return false;
    const std::filesystem::path full = std::filesystem::path(root_) / normalized;

    std::error_code ec;
    std::filesystem::create_directories(full.parent_path(), ec);
    std::ofstream file(full, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    if (size > 0) file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(file);
}

// ---------------------------------------------------------------- MemoryFileSystem

void MemoryFileSystem::addFile(const std::string& path, std::vector<u8> data) {
    const std::string normalized = normalizePath(path);
    if (!normalized.empty()) files_[normalized] = std::move(data);
}

void MemoryFileSystem::addText(const std::string& path, const std::string& text) {
    addFile(path, std::vector<u8>(text.begin(), text.end()));
}

bool MemoryFileSystem::exists(const std::string& path) const {
    const std::string normalized = normalizePath(path);
    return !normalized.empty() && files_.count(normalized) != 0;
}

bool MemoryFileSystem::readFile(const std::string& path, std::vector<u8>& out) const {
    const std::string normalized = normalizePath(path);
    if (normalized.empty()) return false;
    const auto it = files_.find(normalized);
    if (it == files_.end()) return false;
    out = it->second;
    return true;
}

// ---------------------------------------------------------------- VirtualFileSystem

void VirtualFileSystem::mount(std::shared_ptr<IFileSystem> fs) {
    if (fs) mounts_.push_back(std::move(fs));
}

bool VirtualFileSystem::exists(const std::string& path) const {
    for (auto it = mounts_.rbegin(); it != mounts_.rend(); ++it) {
        if ((*it)->exists(path)) return true;
    }
    return false;
}

bool VirtualFileSystem::readFile(const std::string& path, std::vector<u8>& out) const {
    for (auto it = mounts_.rbegin(); it != mounts_.rend(); ++it) {
        if ((*it)->readFile(path, out)) return true;
    }
    return false;
}

}  // namespace vayu
