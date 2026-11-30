#pragma once
// Односторонний почтовый ящик между потоками (seqlock): один писатель, один читатель, T — POD.
// Нужен, чтобы поток Present и игровой поток обменивались позами/решениями без общих структур движка.
#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>
namespace mevr {
template <class T>
class Mailbox {
    static_assert(std::is_trivially_copyable<T>::value, "Mailbox<T>: T должен быть POD");
public:
    void Write(const T& v) {
        const uint32_t s = seq_.load(std::memory_order_relaxed);
        seq_.store(s + 1, std::memory_order_release);              // нечётное: идёт запись
        std::atomic_thread_fence(std::memory_order_release);
        std::memcpy(&data_, &v, sizeof(T));
        std::atomic_thread_fence(std::memory_order_release);
        seq_.store(s + 2, std::memory_order_release);
    }
    // false — ещё ничего не записано или не удалось получить целостную копию за несколько попыток
    bool Read(T* out) const {
        for (int i = 0; i < 8; ++i) {
            const uint32_t a = seq_.load(std::memory_order_acquire);
            if (a == 0) return false;
            if (a & 1u) continue;
            std::atomic_thread_fence(std::memory_order_acquire);
            std::memcpy(out, &data_, sizeof(T));
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq_.load(std::memory_order_acquire) == a) return true;
        }
        return false;
    }
    uint32_t Version() const { return seq_.load(std::memory_order_acquire) >> 1; }
private:
    std::atomic<uint32_t> seq_{0};
    T data_{};
};
}  // namespace mevr
