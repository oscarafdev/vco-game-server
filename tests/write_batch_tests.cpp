#include "vco/protocol/codec.hpp"
#include "vco/runtime/write_batch.hpp"
void write_batch_tests() {
    using namespace vco;
    using namespace vco::protocol;
    std::deque<Bytes> queue;
    std::vector<Bytes> expected;
    std::size_t queued = 0;
    for (int i = 0; i < 1000; ++i) {
        auto message = Writer(i).u8(0xee).u8(0).u8(0xee).data;
        expected.push_back(message);
        auto framed = frame(message);
        queued += framed.size();
        queue.push_back(std::move(framed));
    }
    runtime::WriteBatch first(queue);
    for (int i = 0; i < 1000; ++i) {
        auto message = Writer(i + 1000).u8(0xee).data;
        expected.push_back(message);
        auto framed = frame(message);
        queued += framed.size();
        queue.push_back(std::move(framed));
    }
    Bytes wire;
    auto append = [&](const runtime::WriteBatch &batch) {
        for (auto buffer : batch.buffers) {
            auto begin = static_cast<const std::uint8_t *>(buffer.data());
            wire.insert(wire.end(), begin, begin + buffer.size());
        }
        batch.consume(queue, queued);
    };
    append(first);
    while (!queue.empty())
        append(runtime::WriteBatch(queue));
    Deframer receiver;
    auto decoded = receiver.feed(wire);
    if (queued != 0 || decoded != expected)
        throw std::runtime_error(
            "Batching must preserve native frame contents/order after appending during an in-flight write");
    std::deque<Bytes> large{Bytes(70000, 42), Bytes(1, 7)};
    queued = 70001;
    runtime::WriteBatch oversized(large);
    if (oversized.buffers.size() != 1 || oversized.bytes != 70000)
        throw std::runtime_error(
            "An original large frame must make progress without splitting or starving following frames");
    oversized.consume(large, queued);
    if (large.size() != 1 || queued != 1)
        throw std::runtime_error(
            "Write completion must retain untransmitted frames and exact queue accounting");
    std::cout << "PASS reusable TCP write batches: native escape/frame order, in-flight appends, bounded "
                 "scatter/gather, large-frame progress and queue accounting\n";
}
