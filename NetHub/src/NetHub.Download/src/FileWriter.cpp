#include "nethub/download/FileWriter.hpp"

#include <Windows.h>
#include <algorithm>
#include <limits>
#include <memory>

namespace nethub::download {

namespace {

struct HandleDeleter {
    void operator()(HANDLE h) const noexcept {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }
};

using UniqueHandle = std::unique_ptr<void, HandleDeleter>;

}  // namespace

FileWriter::~FileWriter() {
    Close();
}

bool FileWriter::Open(const std::filesystem::path& part_path, uint64_t total_size, bool preallocate) {
    std::scoped_lock lock(write_mutex_);
    if (handle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }

    std::error_code ec;
    if (part_path.has_parent_path()) {
        std::filesystem::create_directories(part_path.parent_path(), ec);
    }

    HANDLE raw = CreateFileW(
        part_path.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
        nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        return false;
    }

    if (preallocate && total_size > 0) {
        LARGE_INTEGER existing_size{};
        if (GetFileSizeEx(raw, &existing_size) &&
            static_cast<uint64_t>(existing_size.QuadPart) != total_size) {
            LARGE_INTEGER target{};
            target.QuadPart = static_cast<LONGLONG>(total_size);
            if (!SetFilePointerEx(raw, target, nullptr, FILE_BEGIN) || !SetEndOfFile(raw)) {
                CloseHandle(raw);
                return false;
            }
        }
    }

    handle_ = raw;
    part_path_ = part_path;
    return true;
}

bool FileWriter::WriteAt(uint64_t offset, std::span<const std::byte> data) {
    if (data.empty()) {
        return true;
    }

    HANDLE raw = nullptr;
    {
        std::scoped_lock lock(write_mutex_);
        raw = static_cast<HANDLE>(handle_);
    }
    if (raw == nullptr || raw == INVALID_HANDLE_VALUE) {
        return false;
    }

    UniqueHandle ev(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!ev) {
        return false;
    }

    size_t written_total = 0;
    while (written_total < data.size()) {
        const size_t remaining = data.size() - written_total;
        const DWORD chunk = static_cast<DWORD>(
            std::min<size_t>(remaining, static_cast<size_t>(std::numeric_limits<DWORD>::max())));
        const uint64_t cur_offset = offset + written_total;

        ResetEvent(ev.get());
        OVERLAPPED ov{};
        ov.Offset = static_cast<DWORD>(cur_offset & 0xFFFFFFFFULL);
        ov.OffsetHigh = static_cast<DWORD>((cur_offset >> 32) & 0xFFFFFFFFULL);
        ov.hEvent = ev.get();

        DWORD bytes_written = 0;
        const BOOL ok = WriteFile(raw, data.data() + written_total, chunk, &bytes_written, &ov);
        if (!ok) {
            const DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                return false;
            }
            if (!GetOverlappedResult(raw, &ov, &bytes_written, TRUE)) {
                return false;
            }
        }
        if (bytes_written == 0) {
            return false;
        }
        written_total += bytes_written;
    }

    return true;
}

void FileWriter::Close() {
    std::scoped_lock lock(write_mutex_);
    if (handle_ != nullptr) {
        FlushFileBuffers(static_cast<HANDLE>(handle_));
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

bool FileWriter::FinalizeTo(const std::filesystem::path& final_path) {
    Close();
    if (part_path_.empty()) {
        return false;
    }

    std::error_code ec;
    if (final_path.has_parent_path()) {
        std::filesystem::create_directories(final_path.parent_path(), ec);
    }

    if (std::filesystem::exists(final_path, ec)) {
        std::filesystem::remove(final_path, ec);
    }

    std::filesystem::rename(part_path_, final_path, ec);
    return !ec;
}

bool FileWriter::IsOpen() const noexcept {
    return handle_ != nullptr;
}

}  // namespace nethub::download
