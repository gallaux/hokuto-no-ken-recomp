#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace hnk {

// Read-only view of a whole file. Empty when it could not be opened.
class MappedFile {
public:
    explicit MappedFile(const std::filesystem::path& path);
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    std::span<const std::uint8_t> bytes() const noexcept { return {data_, size_}; }

private:
#ifdef _WIN32
    void* mapping_ = nullptr;
#endif
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
};

// Folder holding art.pak and music.pak, built from the player's own PS2 disc.
void set_pack_dir(std::filesystem::path dir);
const std::filesystem::path& pack_dir();

}  // namespace hnk
