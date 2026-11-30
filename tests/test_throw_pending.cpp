#include "harness.hpp"
#include "../core/throw_pending.hpp"
// 30.10: выпавший пикап появляется не в тот же такт, что DropWeapon — добавку скорости броска надо дождаться, а не отбрасывать.
TEST(throw_pending_finds_pickup_that_appears_later) {
    mevr::ThrowPending t; std::set<uint32_t> before{10, 11}; const float v[3] = {1, 2, 3};
    t.Arm(before, v, 1000);
    uint32_t got = 0;
    CHECK(t.Poll(1000, before, &got) == mevr::ThrowPending::None);                 // сразу после броска пикапа ещё нет
    CHECK(t.Poll(1010, before, &got) == mevr::ThrowPending::None);                 // слишком рано для повторного опроса
    std::set<uint32_t> later = before; later.insert(42);
    CHECK(t.Poll(1050, later, &got) == mevr::ThrowPending::Found && got == 42);
    CHECK(!t.active);
    CHECK(t.v[0] == 1 && t.v[2] == 3);
}
TEST(throw_pending_expires_and_is_idle_when_not_armed) {
    mevr::ThrowPending t; uint32_t got = 0; std::set<uint32_t> s;
    CHECK(t.Poll(5, s, &got) == mevr::ThrowPending::None);
    const float v[3] = {0, 0, 0}; t.Arm(s, v, 1000);
    CHECK(t.Poll(1100, s, &got) == mevr::ThrowPending::None);
    CHECK(t.Poll(1900, s, &got) == mevr::ThrowPending::Expired);
    CHECK(!t.active);
}
