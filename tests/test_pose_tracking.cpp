#include "harness.hpp"
#include "../core/pose_tracking.hpp"
using namespace mevr;
TEST(pose_tracking_unknown_is_closed_even_with_stray_bits) {
    ViewsPayload v{};
    for (unsigned bits = 0; bits < 8; ++bits) {
        v.flags = bits << 5;
        const auto t = ReadViewsTracking(v);
        CHECK(!t.known); CHECK(!t.head); CHECK(!t.hand[0]); CHECK(!t.hand[1]);
    }
}
TEST(pose_tracking_all_combinations_and_replacement_preserve_other_flags) {
    ViewsPayload v{};
    const uint32_t other = 0x8000010fu;
    v.flags = other;
    for (unsigned bits = 0; bits < 8; ++bits) {
        SetViewsTracking(v, (bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0);
        const auto t = ReadViewsTracking(v);
        CHECK(t.known); CHECK(t.head == ((bits & 1) != 0));
        CHECK(t.hand[0] == ((bits & 2) != 0)); CHECK(t.hand[1] == ((bits & 4) != 0));
        CHECK((v.flags & ~kViewsTrackingMask) == other);
    }
    SetViewsTracking(v, false, false, false);
    const auto t = ReadViewsTracking(v);
    CHECK(t.known && !t.head && !t.hand[0] && !t.hand[1]);
}
TEST(pose_tracking_seqlock_roundtrip_keeps_independent_hands) {
    ViewsPayload v{}; SetViewsTracking(v, true, false, true);
    SeqBlock<ViewsPayload> b{}; Init(&b); Write(&b, v, 100);
    ViewsPayload out{}; CHECK(Read(&b, &out, 110, 250) == ReadStatus::Ok);
    const auto t = ReadViewsTracking(out);
    CHECK(t.known && t.head && !t.hand[0] && t.hand[1]);
    CHECK(Read(&b, &out, 351, 250) == ReadStatus::Stale);
}
