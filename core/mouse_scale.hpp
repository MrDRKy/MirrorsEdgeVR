#pragma once
// Мышь меню: игра берёт координаты курсора из клиентской области окна как координаты своего кадра (ResX x ResY из ini, у нас 3840x2160),
// а окно подогнано под монитор (например 2560x1440). Без пересчёта курсор попадает по меню в долях client/кадр от нужного места (смещение к левому верхнему углу).
// ScaleMouse переводит координату окна в координаты кадра; при совпадающих размерах это тождество.
namespace mevr {
inline int ScaleMouse(int v, int clientSize, int frameSize) {
    if (clientSize <= 0 || frameSize <= 0 || clientSize == frameSize) return v;
    return (int)((long long)v * frameSize / clientSize);
}
}  // namespace mevr
