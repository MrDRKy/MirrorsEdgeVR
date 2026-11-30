#pragma once
// Главное меню ME — отдельная карта TDMainMenu (TdPlayerController.IsInMainMenu сверяет WorldInfo.GetMapName с "TDMAINMENU").
// Пока она загружена: стерео-дубли и тело-марионетка отключены, кадр уходит хосту плоским (мир-фиксированная плашка + указка).
#include <atomic>
#include <cstdint>
namespace mevr_game {
inline std::atomic<bool> g_menuMap{false};
inline std::atomic<bool> g_tutMap{false};   // карта Tutorial_p: катсцены по старой технологии (замороженный entryCam), новый режим выключен (решение пользователя 04.11)
// Катсцена по детектору core/cine_detect.hpp (игровой поток пишет, рендер читает); камера рендера (render -> игровой поток) для расстояния до пешки. Включение: файл \MeVR\cineanchor.on
inline std::atomic<bool> g_cineNow{false};
// HMD 26.11: экран игры тёмный (смерть Health<=0 / Camera.FadeAmount>=0.9, core CineScreenDark) — рамку/виньетку катсцены не рисуем.
// Игровой поток пишет признак и метку времени (GetTickCount64), рендер доверяет ему не дольше 1 с (CineOverlayFresh).
inline std::atomic<bool> g_screenDark{false};
inline std::atomic<uint64_t> g_screenDarkMs{0};
inline std::atomic<int> g_cineSceneMode{0};
inline std::atomic<bool> g_cineGrabWindow{false};
// 28.11 (видео 16:56): игра повернула контроллер (окно захвата катсцены, возрождение, «запустить главу») — хосту нужно довернуть взгляд игрока туда же, как будто он сам довернул стик.
// seq растёт на каждое событие; yaw — курс игры в конвенции FrameMeta.game_yaw (рад, влево +).
inline std::atomic<uint32_t> g_recenterSeq{0};
inline std::atomic<float> g_recenterYaw{0.f};
inline std::atomic<bool> g_cineCamDriven{false};   // 28.11: камеру ведёт игра (ViewTarget не пешка): полёт в начале обучения — Комфорт даже в Tutorial_p (видео 13:07, 04:43-05:00)
inline std::atomic<uint64_t> g_cineEpoch{0}; // смена карты: сброс фильтра/позиционной опоры рендера
// Фактическое управление игры (игровой поток пишет каждый тик, рендер читает для EffectiveFovScripted): упаковка
// бит0 known | биты1-8 bIgnoreMoveInput | бит9 viewTarget=пешка | биты10-11 bCinematicMode (0 нет данных, 1 выкл, 2 вкл) | бит12 nativeMove | бит13 меню
inline std::atomic<uint32_t> g_gameCtl{0};
inline std::atomic<uint64_t> g_gameCtlStamp{0};
inline std::atomic<float> g_renderCamX{0.f}, g_renderCamY{0.f}, g_renderCamZ{0.f};
inline std::atomic<float> g_vrRefX{0.f}, g_vrRefY{0.f}, g_vrRefZ{0.f}, g_vrRefYaw{0.f}, g_camFwdX{0.f}, g_camFwdY{0.f}, g_camRightX{0.f}, g_camRightY{0.f};   // для пробы [zipprobe] (только чтение)
inline std::atomic<uint32_t> g_nativeModal{0};
inline std::atomic<uint64_t> g_nativeModalStamp{0};
inline std::atomic<uint32_t> g_nativePauseOverlayOwner{0};
}
