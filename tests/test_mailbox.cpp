#include <thread>
#include "harness.hpp"
#include "../core/mailbox.hpp"
using namespace mevr;
namespace { struct Rec { double a, b, c; uint32_t k; }; }
TEST(mailbox_empty_reads_false_then_returns_last_write) {
    Mailbox<Rec> m; Rec r{};
    CHECK(!m.Read(&r));
    m.Write({1, 2, 3, 4}); CHECK(m.Read(&r)); CHECK(r.k == 4 && r.b == 2);
    m.Write({5, 6, 7, 8}); CHECK(m.Read(&r)); CHECK(r.k == 8 && r.c == 7);
    CHECK(m.Version() == 2);
}
TEST(mailbox_no_torn_reads_under_concurrent_writer) {
    Mailbox<Rec> m; std::atomic<bool> stop{false}; long torn = 0, reads = 0;
    std::thread w([&] { uint32_t i = 1; while (!stop) { m.Write({double(i), double(i) * 2, double(i) * 3, i}); ++i; std::this_thread::yield(); } });
    while (m.Version() == 0) std::this_thread::yield();
    for (int n = 0; n < 200000; ++n) { Rec r; if (m.Read(&r)) { ++reads; if (r.b != r.a * 2 || r.c != r.a * 3 || r.k != (uint32_t)r.a) ++torn; } }
    stop = true; w.join(); std::printf("[mailbox] чтений %ld, рваных %ld%c", reads, torn, 10);
    CHECK(reads > 100); CHECK(torn == 0);
}
