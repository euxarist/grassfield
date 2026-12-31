#pragma once

// Where the picture of a drag and drop stands from the pointer (DragIcon.cpp). Pure, no Hyprland: compositor/tests/DragIconTest.cpp.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gf::dragicon {

    // At most this many new surfaces of one client are watched for becoming a drag's picture (stability audit of 2026-12-30,
    // ST-P03: a client that makes surfaces and never gives them a role was watched for each of them, and every new surface
    // and every wl_surface.offset request walked them all). A drag's picture is made right before its drag, so the newest
    // ones are kept.
    inline constexpr size_t kMaxWatchedPerClient = 16;

    // The watches to drop before one more of the same client is added: `held` are that client's that are no drag's picture
    // yet, oldest first.
    inline std::vector<uint64_t> dropsForOneMore(std::span<const uint64_t> held) {
        if (held.size() < kMaxWatchedPerClient)
            return {};
        const auto first = held.first(held.size() - kMaxWatchedPerClient + 1);
        return {first.begin(), first.end()};
    }

    // The sum of the moves a client asked for its drag picture (wl_surface.offset, or wl_surface.attach's x and y): each one is
    // relative to the buffer before it (wayland.xml), so the picture stands at their sum from the pointer.
    class COffset {
      public:
        struct SPoint {
            double x = 0, y = 0;
        };

        // A commit: `moved` when it carried an offset, `by` that offset. Returns where the picture stands now.
        SPoint commit(bool moved, SPoint by) {
            if (moved) {
                m_at.x += by.x;
                m_at.y += by.y;
            }
            return m_at;
        }

      private:
        SPoint m_at;
    };

} // namespace gf::dragicon
