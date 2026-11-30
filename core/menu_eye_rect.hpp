#pragma once
// Видимость плашки меню в половине кадра одного глаза (N-MENU-2, docs/research/ME_MENU_PATH_MAP_2026_11_01.md).
// Раньше плашка пропускалась в глазу целиком, если хоть один её край выходил за половину глаза. Теперь решает пересечение:
// видимая часть остаётся, лишнее отсекает scissor глаза. Ограничение D3D9: viewport обязан лежать внутри цели.
namespace mevr {

enum class EyeRectVerdict { Hidden, Draw, OffTarget };

// fx,fy,w,h — прямоугольник плашки в пикселях цели; L,T,R,B — половина кадра глаза; TW,TH — размер цели.
// Hidden: плашка мала или не пересекает глаз. OffTarget: пересекает глаз, но вылезает за цель (viewport недопустим, рисовать нельзя).
inline EyeRectVerdict ClassifyPanelInEye(float fx, float fy, float w, float h, float L, float T, float R, float B, float TW, float TH) {
    if (!(w >= 8.f) || !(h >= 8.f)) return EyeRectVerdict::Hidden;
    if (!(fx < R && fx + w > L && fy < B && fy + h > T)) return EyeRectVerdict::Hidden;
    if (fx < 0.f || fy < 0.f || fx + w > TW || fy + h > TH) return EyeRectVerdict::OffTarget;
    return EyeRectVerdict::Draw;
}

}  // namespace mevr
