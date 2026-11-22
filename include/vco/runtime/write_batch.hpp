#pragma once
#include "vco/common.hpp"
#include <asio.hpp>
#include <deque>
namespace vco::runtime {
// Borrow complete queued frames until async_write completes. Appending to the deque preserves buffers.
struct WriteBatch {
    std::vector<asio::const_buffer> buffers;
    std::size_t bytes = 0;
    explicit WriteBatch(const std::deque<Bytes> &queue) {
        buffers.reserve(16);
        for (auto &frame : queue) {
            if (!buffers.empty() && (buffers.size() >= 16 || bytes + frame.size() > 64 * 1024))
                break;
            buffers.push_back(asio::buffer(frame));
            bytes += frame.size();
        }
    }
    void consume(std::deque<Bytes> &queue, std::size_t &queued_bytes) const {
        for (std::size_t i = 0; i < buffers.size(); ++i)
            queue.pop_front();
        queued_bytes -= bytes;
    }
};
} // namespace vco::runtime
