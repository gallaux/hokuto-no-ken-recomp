#include "game/ps2/mapped_file.h"

#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace hnk {
namespace {
std::filesystem::path g_dir;
}

void set_pack_dir(std::filesystem::path dir) {
    g_dir = std::move(dir);
}
const std::filesystem::path& pack_dir() {
    return g_dir;
}

#ifdef _WIN32
MappedFile::MappedFile(const std::filesystem::path& path) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0)
        mapping_ = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(file);
    if (!mapping_)
        return;
    data_ = static_cast<const std::uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
    if (data_)
        size_ = static_cast<std::size_t>(size.QuadPart);
}

MappedFile::~MappedFile() {
    if (data_)
        UnmapViewOfFile(data_);
    if (mapping_)
        CloseHandle(mapping_);
}
#else
MappedFile::MappedFile(const std::filesystem::path& path) {
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0)
        return;
    struct stat info{};
    if (fstat(file, &info) == 0 && info.st_size > 0) {
        const auto size = static_cast<std::size_t>(info.st_size);
        void* view = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, file, 0);
        if (view != MAP_FAILED) {
            data_ = static_cast<const std::uint8_t*>(view);
            size_ = size;
        }
    }
    close(file);
}

MappedFile::~MappedFile() {
    if (data_)
        munmap(const_cast<std::uint8_t*>(data_), size_);
}
#endif

}  // namespace hnk
