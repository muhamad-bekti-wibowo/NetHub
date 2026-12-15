#include "nethub/download/Segment.hpp"

#include <algorithm>

namespace nethub::download {

std::vector<Segment> SegmentScheduler::CreateInitialSegments(uint64_t total_bytes,
                                                             uint32_t desired_count,
                                                             bool supports_range) {
    std::vector<Segment> out;
    if (total_bytes == 0 || !supports_range) {
        Segment s;
        s.index = 0;
        s.start_offset = 0;
        s.current_offset = 0;
        s.end_offset = total_bytes > 0 ? (total_bytes - 1) : 0;
        s.state = SegmentState::Pending;
        out.push_back(s);
        return out;
    }

    uint32_t count = std::max<uint32_t>(1, desired_count);
    const uint64_t max_by_min_size = std::max<uint64_t>(1, total_bytes / kDefaultMinSplitBytes);
    if (count > max_by_min_size) {
        count = static_cast<uint32_t>(max_by_min_size);
    }

    const uint64_t chunk = total_bytes / count;
    const uint64_t remainder = total_bytes % count;

    uint64_t cursor = 0;
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t len = chunk + (i < remainder ? 1ULL : 0ULL);
        Segment seg;
        seg.index = i;
        seg.start_offset = cursor;
        seg.current_offset = cursor;
        seg.end_offset = cursor + len - 1;
        seg.state = SegmentState::Pending;
        out.push_back(seg);
        cursor += len;
    }

    return out;
}

std::optional<Segment> SegmentScheduler::TrySplitLargestSegment(std::vector<Segment>& segments,
                                                                uint64_t min_split_bytes) {
    Segment* best = nullptr;
    uint64_t best_remaining = 0;

    for (auto& seg : segments) {
        if (seg.state != SegmentState::Running && seg.state != SegmentState::Pending) {
            continue;
        }
        const uint64_t rem = seg.RemainingBytes(true);
        if (rem >= min_split_bytes * 2 && rem > best_remaining) {
            best = &seg;
            best_remaining = rem;
        }
    }

    if (best == nullptr) {
        return std::nullopt;
    }

    const uint64_t half = best_remaining / 2;
    const uint64_t split_point = best->current_offset + half;
    if (split_point <= best->current_offset || split_point > best->end_offset) {
        return std::nullopt;
    }

    const uint64_t original_end = best->end_offset;
    best->end_offset = split_point - 1;

    uint32_t next_index = 0;
    for (const auto& seg : segments) {
        next_index = std::max(next_index, seg.index + 1);
    }

    Segment spawned;
    spawned.index = next_index;
    spawned.start_offset = split_point;
    spawned.current_offset = split_point;
    spawned.end_offset = original_end;
    spawned.state = SegmentState::Pending;
    segments.push_back(spawned);
    return spawned;
}

}  // namespace nethub::download
