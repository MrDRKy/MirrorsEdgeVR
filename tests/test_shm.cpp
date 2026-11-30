#include <atomic>
#include <chrono>
#include <thread>
#include "../core/shm_protocol.hpp"
#include "harness.hpp"
using namespace mevr;
using Views = SeqBlock<ViewsPayload>;

static ViewsPayload Sample(uint64_t id) {
    ViewsPayload v;
    v.frame_id = id; v.host_time_ms = 1000; v.session_state = 5;
    v.eye[0].pose.p = {-0.032f, 1.6f, 0.f}; v.eye[1].pose.p = {0.032f, 1.6f, 0.f};
    v.eye[0].fov = {-0.9f, 0.7f, 0.8f, -0.9f};
    v.stick[1] = 0.5f; v.buttons = 3;
    return v;
}
TEST(shm_fresh_block_is_not_ready) {
    Views b; Init(&b);
    ViewsPayload out;
    CHECK(Read(&b, &out, 0, 100) == ReadStatus::NotReady);
    CHECK(b.magic == kMagic && b.version == kVersion);
}
TEST(shm_zeroed_memory_is_not_ready) {
    Views b; ViewsPayload out;
    CHECK(Read(&b, &out, 0, 100) == ReadStatus::NotReady);
}
TEST(shm_roundtrip) {
    Views b; Init(&b);
    auto in = Sample(7);
    Write(&b, in, 1000);
    ViewsPayload out;
    CHECK(Read(&b, &out, 1010, 100) == ReadStatus::Ok);
    CHECK(out.frame_id == 7 && out.buttons == 3 && out.session_state == 5);
    CHECK_NEAR(out.eye[1].pose.p.x, 0.032, 1e-7);
    CHECK_NEAR(out.eye[0].fov.left, -0.9, 1e-7);
    CHECK_NEAR(out.stick[1], 0.5, 1e-7);
}
TEST(shm_bad_version_rejected) {
    Views b; Init(&b); Write(&b, Sample(1), 0);
    b.version = 99;
    ViewsPayload out;
    CHECK(Read(&b, &out, 0, 100) == ReadStatus::BadVersion);
}
TEST(shm_writer_in_progress_is_busy_and_out_untouched) {
    Views b; Init(&b); Write(&b, Sample(1), 0);
    b.seq = b.seq | 1u;  // писатель посередине
    ViewsPayload out; out.frame_id = 4242;
    CHECK(Read(&b, &out, 0, 100) == ReadStatus::Busy);
    CHECK(out.frame_id == 4242);
}
TEST(shm_stale_detection) {
    Views b; Init(&b); Write(&b, Sample(1), 1000);
    ViewsPayload out;
    CHECK(Read(&b, &out, 1500, 200) == ReadStatus::Stale);
    CHECK(Read(&b, &out, 1100, 200) == ReadStatus::Ok);
}
TEST(shm_framemeta_roundtrip) {
    SeqBlock<FrameMeta> b; Init(&b);
    FrameMeta m; m.frame_id = 9; m.request_frame_id = 8; m.slot = 1; m.shared_handle[1][1] = 0xABCD; m.width = 3200; m.height = 1800;
    Write(&b, m, 50);
    m.board.state = 3; m.board.hand = 2; m.board.place_t = 0.5f; m.board.dir_x = 0.6f; m.board.dir_z = -0.8f; Write(&b, m, 51);
    FrameMeta o;
    CHECK(Read(&b, &o, 60, 100) == ReadStatus::Ok);
    CHECK(o.board.state == 3 && o.board.hand == 2 && o.board.place_t == 0.5f && o.board.dir_x == 0.6f && o.board.dir_z == -0.8f);
    CHECK(o.shared_handle[1][1] == 0xABCD && o.slot == 1 && o.request_frame_id == 8 && o.width == 3200);
}
TEST(shm_no_torn_reads_under_contention) {
    Views b; Init(&b);
    std::atomic<bool> stop{false};
    std::thread w([&] {
        for (uint64_t n = 1; !stop.load(); ++n) {
            ViewsPayload v = Sample(n);
            v.host_time_ms = n; v.buttons = (uint32_t)n; v.eye[0].pose.p.x = (float)n; v.stick[0] = (float)n;
            Write(&b, v, 0);
            for (volatile int spin = 0; spin < 200; ++spin) {}   // писатель пишет раз в кадр, а не в плотном цикле
        }
    });
    int ok = 0, bad = 0;
    const auto t_end = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);   // окно по времени, а не по числу итераций
    while (std::chrono::steady_clock::now() < t_end) {
        ViewsPayload o;
        if (Read(&b, &o, 0, ~0ull) == ReadStatus::Ok) {
            ++ok;
            if (o.host_time_ms != o.frame_id || o.buttons != (uint32_t)o.frame_id ||
                o.eye[0].pose.p.x != (float)o.frame_id || o.stick[0] != (float)o.frame_id) ++bad;
        }
    }
    stop = true; w.join();
    CHECK(ok > 1000);
    CHECK(bad == 0);
}
