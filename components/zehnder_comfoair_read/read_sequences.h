#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "read_timing.h"

namespace zehnder_comfoair_q {

// The existing fire-and-forget producer needs one sequence at destination 1.
// Read sessions reserve at most three there, so controls never wait or disappear.
// Both active and completed/legacy leases are held for the established timeout:
// a sequence cannot be reused until its cooldown expires. If every sequence is
// active or cooling down the caller receives false; no sequence is fabricated or
// silently reused. A legacy reservation is immediate transmission, so it marks
// the chosen sequence held for the timeout as well.
template <std::size_t Capacity> class ReadSequences {
 public:
    constexpr uint32_t retention_ms() const { return READ_TIMEOUT_MS; }

    bool reserve_engine(uint8_t node, uint32_t now, uint8_t &sequence) {
        expire(now);
        auto *entry = find_(node, true);
        if (!entry) return false;
        unsigned active = 0;
        for (bool used : entry->active) active += used;
        if (node == 1 && active >= 3) return false;
        for (uint8_t i = 0; i < 4; ++i) {
            if (!entry->active[i] && !entry->held[i]) {
                entry->active[i] = true;
                sequence = i;
                return true;
            }
        }
        return false;
    }

    bool reserve_legacy(uint8_t node, uint8_t preferred, uint32_t now, uint8_t &sequence) {
        expire(now);
        auto *entry = find_(node, true);
        if (!entry) return false;
        for (uint8_t offset = 0; offset < 4; ++offset) {
            const uint8_t i = uint8_t((preferred + offset) & 3);
            if (!entry->active[i] && !entry->held[i]) {
                entry->held[i] = true;
                entry->since[i] = now;
                sequence = i;
                return true;
            }
        }
        return false;
    }

    void release_engine(uint8_t node, uint8_t sequence, uint32_t now) {
        auto *entry = find_(node, false);
        if (!entry || sequence > 3) return;
        entry->active[sequence] = false;
        entry->held[sequence] = true;
        entry->since[sequence] = now;
    }

    void expire(uint32_t now) {
        for (auto &entry : entries_) {
            for (std::size_t i = 0; i < 4; ++i)
                if (entry.held[i] && uint32_t(now - entry.since[i]) >= READ_TIMEOUT_MS)
                    entry.held[i] = false;
            bool busy = false;
            for (std::size_t i = 0; i < 4; ++i) busy |= entry.active[i] || entry.held[i];
            if (!busy) entry = Entry{};
        }
    }

 private:
    struct Entry {
        uint8_t node = 0;
        bool active[4] = {};
        bool held[4] = {};
        uint32_t since[4] = {};
    };

    Entry *find_(uint8_t node, bool create) {
        if (node == 0 || node > 63) return nullptr;
        for (auto &entry : entries_) if (entry.node == node) return &entry;
        if (create) for (auto &entry : entries_) if (entry.node == 0) {
            entry.node = node;
            return &entry;
        }
        return nullptr;
    }

    std::array<Entry, Capacity> entries_{};
};
}  // namespace zehnder_comfoair_q
