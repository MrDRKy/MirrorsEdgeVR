// Пункт 5 спеки: признак «вершинный шейдер берёт позицию из c0..c3» по байткоду SM2/SM3 (без D3DX: токены собраны вручную).
#include <cstdint>
#include <vector>
#include "../core/shader_scan.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
constexpr uint32_t kEnd = 0x0000FFFFu;
uint32_t Dst(uint32_t type, uint32_t idx, uint32_t mask = 0xF) { return 0x80000000u | ((type & 7) << 28) | (((type >> 3) & 3) << 11) | (mask << 16) | idx; }
uint32_t Src(uint32_t type, uint32_t idx, bool rel = false) { return 0x80000000u | ((type & 7) << 28) | (((type >> 3) & 3) << 11) | 0x00E40000u | (rel ? 0x2000u : 0) | idx; }
uint32_t Op(uint32_t op, uint32_t len) { return op | (len << 24); }
const uint32_t kInput = 1, kConst = 2, kRast = 4, kTemp = 0;
void Dp4(std::vector<uint32_t>& v, uint32_t cidx) { v.push_back(Op(9, 2 + 0)); v.push_back(Dst(kRast, 0, 1)); v.push_back(Src(kInput, 0)); v.push_back(Src(kConst, cidx)); }
// dp4 имеет 3 операнда: len = 3 (dst, src0, src1)
void Dp4_3(std::vector<uint32_t>& v, uint32_t cidx) { v.push_back(Op(9, 3)); v.push_back(Dst(kRast, 0, 1)); v.push_back(Src(kInput, 0)); v.push_back(Src(kConst, cidx)); }
}  // namespace

TEST(shaderscan_four_dp4_with_c0_to_c3_is_scene_transform) {
    std::vector<uint32_t> s{0xFFFE0200u};
    for (uint32_t c = 0; c < 4; ++c) Dp4_3(s, c);
    s.push_back(kEnd);
    CHECK(VsUsesSceneMatrix(s.data()));
    CHECK(ScanVsConstMask(s.data()) == 0xF);
}
TEST(shaderscan_other_constants_are_not_scene) {
    std::vector<uint32_t> s{0xFFFE0300u};
    for (uint32_t c = 4; c < 8; ++c) Dp4_3(s, c);
    s.push_back(kEnd);
    CHECK(!VsUsesSceneMatrix(s.data()));
    CHECK(ScanVsConstMask(s.data()) == 0);
}
TEST(shaderscan_partial_use_is_not_scene) {
    std::vector<uint32_t> s{0xFFFE0200u};
    Dp4_3(s, 0); Dp4_3(s, 1);
    s.push_back(kEnd);
    CHECK(!VsUsesSceneMatrix(s.data()));
    CHECK(ScanVsConstMask(s.data()) == 0x3);
}
TEST(shaderscan_m4x4_covers_four_registers) {
    std::vector<uint32_t> s{0xFFFE0200u};
    s.push_back(Op(20, 3)); s.push_back(Dst(kRast, 0)); s.push_back(Src(kInput, 0)); s.push_back(Src(kConst, 0));
    s.push_back(kEnd);
    CHECK(VsUsesSceneMatrix(s.data()));
}
TEST(shaderscan_def_and_comment_are_skipped) {
    std::vector<uint32_t> s{0xFFFE0200u};
    s.push_back(0x0003FFFEu); s.push_back(Src(kConst, 0)); s.push_back(Src(kConst, 1)); s.push_back(Src(kConst, 2));   // комментарий из 3 слов
    s.push_back(Op(81, 5)); s.push_back(Dst(kConst, 0)); s.push_back(0x3F800000u); s.push_back(0); s.push_back(0); s.push_back(0);   // def c0
    s.push_back(Op(1, 2)); s.push_back(Dst(kTemp, 0)); s.push_back(Src(kConst, 10));   // mov r0, c10
    s.push_back(kEnd);
    CHECK(ScanVsConstMask(s.data()) == 0);
}
TEST(shaderscan_relative_addressing_is_ignored) {
    std::vector<uint32_t> s{0xFFFE0300u};
    s.push_back(Op(1, 3)); s.push_back(Dst(kTemp, 0)); s.push_back(Src(kConst, 0, true)); s.push_back(0xB0E40000u);   // mov r0, c[a0.x+0]
    s.push_back(kEnd);
    CHECK(ScanVsConstMask(s.data()) == 0);
}
TEST(shaderscan_bad_input_is_rejected) {
    uint32_t pixel[2] = {0xFFFF0200u, kEnd};   // pixel shader
    CHECK(!VsUsesSceneMatrix(pixel));
    CHECK(!VsUsesSceneMatrix(nullptr));
    std::vector<uint32_t> s{0xFFFE0200u};
    s.push_back(Op(1, 0));   // инструкция с длиной 0: битый поток
    CHECK(ScanVsConstMask(s.data()) == 0xFFFFFFFFu);
}
