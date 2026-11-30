#pragma once
// Пункт 2 спеки: seqlock-блоки хост<->игра (в общей памяти, одна запись — много чтений).
#include <atomic>
#include <cstdint>
#include <cstring>
#include "mevr_math.hpp"
namespace mevr {
constexpr uint32_t kMagic = 0x5256454Du;  // "MEVR"
constexpr uint32_t kVersion = 5; // Private proposal; separate _v5 mapping names.
struct EyeFov { float left = 0, right = 0, up = 0, down = 0; };  // радианы, как в OpenXR
struct EyeView { Pose pose; EyeFov fov; };
struct HapticCmd {              // вибрация: игра -> хост; seq растёт на каждое событие, хост применяет новую команду один раз
    uint32_t seq = 0, mask = 0;     // mask: бит0 левая, бит1 правая
    float amp = 0, ms = 0;          // сила 0..1, длительность мс
};
struct HapticPacket {uint64_t epoch=0,ordinal=0,createdMs=0;HapticCmd command{};};
struct HapticAck {uint64_t epoch=0,ordinal=0;};
struct ViewsPayload {  // хост -> игра
    uint64_t frame_id = 0;
    uint64_t host_time_ms = 0;
    uint32_t session_state = 0;
    uint32_t flags = 0;          // биты0–3: размер/STAGE/scripted/menu; optional tracking bits4–7 см. pose_tracking.hpp
    uint32_t rec_width = 0, rec_height = 0;   // рекомендуемый размер кадра на глаз
    EyeView eye[2];
    Pose head;
    Pose hand[2];                // позы рук (grip), OpenXR-оси
    float stick[4] = {0, 0, 0, 0};  // lx ly rx ry
    float trigger[2] = {0, 0}, grip[2] = {0, 0};
    uint32_t buttons = 0;
    Vec3 ref_pos;                // опорная поза головы (владелец — хост): позиция STAGE и курс при рекалибровке
    float ref_yaw = 0;
    uint32_t ref_valid = 0;
    float base_yaw = 0;          // база курса взгляда (рад, влево +): взгляд E = base_yaw + (yaw головы − ref_yaw); ведёт хост
    uint32_t base_valid = 0;
    // режим «марионетка» (прокси ведёт тело Traversal): сырой ввод и выход GestureTracker без правок хоста
    Vec3 aim_dir[2];             // куда смотрит ладонь (−Z aim pose), оси OpenXR
    float run_intensity = 0;     // 0..1 от маха рук
    uint32_t jump_seq = 0;       // счётчик импульсов прыжка (растёт на каждый jumpCandidate)
    uint32_t gest_blocked = 0;   // vrgest::Block*
    uint32_t aim_valid = 0;      // aim_dir валиден
    uint64_t haptic_epoch = 0; HapticAck haptic_ack; // host session nonce and consumed decision
};
struct BoardState {   // доска для отрисовки хостом (state как SkateBoardState: 0 Stowed,1 InHand,2 Placing,3 Riding,4 Air)
    uint32_t state = 0, hand = 0, from_air = 0;   // hand: 1 левая, 2 правая
    float place_t = 0, dir_x = 0, dir_z = -1;     // dir — курс доски в STAGE (горизонталь)
};
struct FrameMeta {  // игра -> хост
    uint64_t frame_id = 0;
    uint64_t request_frame_id = 0;  // на какой запрос позы отвечает кадр
    uint32_t slot = 0;              // какой из двух буферов готов
    uint32_t shared_handle[2][2] = {{0, 0}, {0, 0}};   // [слот][глаз] legacy shared handle (D3D9Ex RT)
    uint32_t width = 0, height = 0, format = 0;
    float game_yaw = 0;             // курс игровой камеры (рад, влево +); валиден при game_yaw_valid
    uint32_t game_yaw_valid = 0, scripted = 0;   // scripted: прокси опознал скриптовую камеру (FOV)
    uint32_t recenter_seq = 0; float recenter_yaw = 0;   // 28.11: игра повернула контроллер (катсцена/возрождение): хост доворачивает взгляд на recenter_yaw (game_yaw-конвенция)
    uint32_t mode = 0;              // 0 стерео (мир), 1 плоский экран (видео/загрузка): показывать на head-locked экране
    EyeView used[2];                // позы/FOV, с которыми реально отрисован кадр (OpenXR-оси)
    uint32_t ui_world = 0;          // 1: интерфейс игры (главное меню) нарисован плашкой, закреплённой в мире (STAGE) — хост ведёт по ней указку
    float ui_pos[3] = {0, 0, 0}, ui_yaw = 0, ui_w = 0;   // центр плашки (STAGE, м), курс головы при установке (рад, HeadYawXr), ширина (м)
    BoardState board;               // версия 3: видимая доска
    HapticPacket haptic_packet; // retained event, repeated until ack/TTL
    HapticCmd haptic;               // версия 4: вибрация
};
enum class ReadStatus { Ok, NotReady, BadVersion, Busy, Stale };

template <class T>
struct SeqBlock {
    uint32_t magic = 0;
    uint32_t version = 0;
    volatile uint32_t seq = 0;  // нечётный — идёт запись; 0 — ещё не писали
    uint32_t reserved = 0;
    uint64_t write_time_ms = 0;
    T payload;
};

template <class T>
inline void Init(SeqBlock<T>* b) {
    b->seq = 0;
    b->write_time_ms = 0;
    b->payload = T{};
    b->version = kVersion;
    std::atomic_thread_fence(std::memory_order_release);
    b->magic = kMagic;
}
template <class T>
inline void Write(SeqBlock<T>* b, const T& v, uint64_t now_ms) {
    uint32_t s = b->seq;
    b->seq = s + 1;  // нечётное: пишем
    std::atomic_thread_fence(std::memory_order_seq_cst);
    b->write_time_ms = now_ms;
    std::memcpy(&b->payload, &v, sizeof(T));
    std::atomic_thread_fence(std::memory_order_seq_cst);
    b->seq = (s + 2 == 0) ? 2u : s + 2;   // 0 зарезервирован («ещё не писали»): при переполнении пропускаем
}
template <class T>
inline ReadStatus Read(const SeqBlock<T>* b, T* out, uint64_t now_ms, uint64_t max_age_ms) {
    if (b->magic != kMagic) return ReadStatus::NotReady;
    if (b->version != kVersion) return ReadStatus::BadVersion;
    for (int attempt = 0; attempt < 16; ++attempt) {
        uint32_t s1 = b->seq;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (s1 == 0) return ReadStatus::NotReady;
        if (s1 & 1u) continue;
        alignas(T) unsigned char tmp[sizeof(T)];
        uint64_t wt = b->write_time_ms;
        std::memcpy(tmp, &b->payload, sizeof(T));
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (b->seq != s1) continue;
        std::memcpy(out, tmp, sizeof(T));
        return (now_ms > wt && now_ms - wt > max_age_ms) ? ReadStatus::Stale : ReadStatus::Ok;
    }
    return ReadStatus::Busy;
}
}  // namespace mevr
