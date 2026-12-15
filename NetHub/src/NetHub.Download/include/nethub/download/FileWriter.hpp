#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <span>
#include <string>

namespace nethub::download {

class FileWriter {
public:
    FileWriter() = default;
    ~FileWriter();

    FileWriter(const FileWriter&) = delete;
    FileWriter& operator=(const FileWriter&) = delete;
    FileWriter(FileWriter&&) = delete;
    FileWriter& operator=(FileWriter&&) = delete;

    // Opens or creates the .part file and optionally pre-allocates `total_size` bytes.
    bool Open(const std::filesystem::path& part_path, uint64_t total_size, bool preallocate);

    // Writes `data` at byte `offset` using Win32 OVERLAPPED positional I/O.
    bool WriteAt(uint64_t offset, std::span<const std::byte> data);

    // Flushes buffers and closes the underlying file handle.
    void Close();

    // Closes handle and atomically renames .part file to `final_path`.
    bool FinalizeTo(const std::filesystem::path& final_path);

    [[nodiscard]] bool IsOpen() const noexcept;
    [[nodiscard]] const std::filesystem::path& PartPath() const noexcept { return part_path_; }

private:
    void* handle_{nullptr};  // HANDLE (INVALID_HANDLE_VALUE == nullptr when closed)
    std::filesystem::path part_path_;
    std::mutex write_mutex_;
};

}  // namespace nethub::download
