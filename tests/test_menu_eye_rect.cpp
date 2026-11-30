#include "harness.hpp"
#include "../core/menu_eye_rect.hpp"
#include <limits>

using mevr::ClassifyPanelInEye;
using mevr::EyeRectVerdict;

namespace {
// цель 2000x1000, правый глаз: x 1000..2000
constexpr float TW = 2000.f, TH = 1000.f, L = 1000.f, R = 2000.f, T = 0.f, B = 1000.f;
}

TEST(menu_eye_rect_fully_inside_draws) {
    CHECK(ClassifyPanelInEye(1300, 200, 400, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Draw);
}

TEST(menu_eye_rect_spilling_into_neighbour_eye_still_draws) {
    // центр плашки в глазу, но левый край заходит в левую половину: раньше пропускалась целиком
    CHECK(ClassifyPanelInEye(900, 200, 400, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Draw);
}

TEST(menu_eye_rect_center_outside_eye_but_edge_visible_draws) {
    // центр (x=800) левее глаза, правый край (1050) в глазу
    CHECK(ClassifyPanelInEye(550, 200, 500, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Draw);
}

TEST(menu_eye_rect_no_overlap_is_hidden) {
    CHECK(ClassifyPanelInEye(300, 200, 400, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Hidden);
    CHECK(ClassifyPanelInEye(1300, 1100, 400, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Hidden);
}

TEST(menu_eye_rect_tiny_or_invalid_is_hidden) {
    CHECK(ClassifyPanelInEye(1300, 200, 4, 300, L, T, R, B, TW, TH) == EyeRectVerdict::Hidden);
    CHECK(ClassifyPanelInEye(1300, 200, 400, 5, L, T, R, B, TW, TH) == EyeRectVerdict::Hidden);
    CHECK(ClassifyPanelInEye(1300, 200, std::numeric_limits<float>::quiet_NaN(), 300, L, T, R, B, TW, TH) == EyeRectVerdict::Hidden);
}

TEST(menu_eye_rect_beyond_target_edge_is_off_target_not_drawn) {
    // правый край правого глаза: viewport вышел бы за цель
    CHECK(ClassifyPanelInEye(1800, 200, 400, 300, L, T, R, B, TW, TH) == EyeRectVerdict::OffTarget);
    // левый край левого глаза
    CHECK(ClassifyPanelInEye(-100, 200, 400, 300, 0, T, 1000, B, TW, TH) == EyeRectVerdict::OffTarget);
}
