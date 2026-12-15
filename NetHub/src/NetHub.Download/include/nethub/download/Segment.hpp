#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace nethub::download {

enum class SegmentState : int {
    Pending = 0,
    Running = 1,
    Paused = 2,
    Completed = 3,
    Failed = 4,
};

struct Segment {
    int64_t id{0};
    uint32_t index{0};
    uint64_t start_offset{0};
    uint64_t current_offset{0};
    uint64_t end_offset{0};  // Inclusive when size known; 0 when unknown total size
    SegmentState state{SegmentState::Pending};
    uint32_t retry_count{0};

    [[nodiscard]] uint64_t DownloadedBytes() const noexcept {
        return current_offset >= start_offset ? (current_offset - start_offset) : 0;
    }

    [[nodiscard]] uint64_t RemainingBytes(bool known_size) const noexcept {
        if (!known_size) {
            return 0;
        }
        if (current_offset > end_offset) {
            return 0;
        }
        return (end_offset - current_offset) + 1;
    }
};

class SegmentScheduler {
public:
    static constexpr uint64_t kDefaultMinSplitBytes = 256ULL * 1024ULL;
    static constexpr uint64_t kDefaultBufferBytes = 256ULL * 1024ULL;

    [[nodiscard]] static std::vector<Segment> CreateInitialSegments(uint64_t total_bytes,
                                                                    uint32_t desired_count,
                                                                    bool supports_range);

    // Splits the running segment with the largest remaining range in half.
    // Returns the newly created segment if a split occurred.
    [[nodiscard]] static std::optional<Segment> TrySplitLargestSegment(
        std::vector<Segment>& segments,
        uint64_t min_split_bytes = kDefaultMinSplitBytes);
};

}  // namespace nethub::download
