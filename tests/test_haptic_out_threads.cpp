// Регресс 19.10: поток Present в ME меняется (смена уровня/меню); приёмник вибрации не должен после этого отбрасывать всё навсегда.
#include "../game/haptic_out.hpp"
#include "harness.hpp"
#include <thread>
using mevr_game::HapticOut;
TEST(haptic_out_consumer_survives_thread_change) {
    mevr::HapticAck ack{};
    mevr::HapticPacket first;
    std::thread a([&] { first = HapticOut::Read(7, ack, GetTickCount64()); });   // поток A «владеет» приёмником
    a.join();
    HapticOut::Fire(3, 1.0f, 100.f);   // команда после начала эпохи
    mevr::HapticPacket got;
    std::thread b([&] { for (int i = 0; i < 5 && got.command.seq == 0; ++i) got = HapticOut::Read(7, ack, GetTickCount64()); });   // поток B (новый поток Present)
    b.join();
    CHECK(got.command.seq != 0);
    CHECK(got.command.mask == 3u);
    CHECK(HapticOut::WrongConsumerAttempts() >= 1u);   // смена потока посчитана
}
