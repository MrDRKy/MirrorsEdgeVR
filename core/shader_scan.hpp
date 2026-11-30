#pragma once
// Разбор байткода D3D9 vertex shader (SM2/SM3): какие регистры констант c0..c3 читаются как источники.
// Нужен, чтобы дублировать в стерео только draw, чей вершинный шейдер берёт позицию из матрицы сцены (c0..c3).
#include <cstddef>
#include <cstdint>
namespace mevr {
// Возвращает битовую маску прочитанных констант c0..c3 (бит i = c_i). 0xFFFFFFFF — разбор не удался.
inline uint32_t ScanVsConstMask(const uint32_t* t, size_t max_tokens = 4096) {
    if (!t || (t[0] >> 16) != 0xFFFEu) return 0xFFFFFFFFu;
    uint32_t mask = 0;
    size_t i = 1;
    while (i < max_tokens) {
        const uint32_t tok = t[i];
        if (tok == 0x0000FFFFu) return mask;   // END
        const uint32_t op = tok & 0xFFFFu;
        if (op == 0xFFFEu) { i += ((tok >> 16) & 0x7FFFu) + 1; continue; }   // comment
        const uint32_t len = (tok >> 24) & 0xFu;
        if (len == 0 && op != 0) return 0xFFFFFFFFu;   // не SM2+
        const bool noDst = (op == 0 || op == 25 || op == 26 || op == 28 || op == 29 || op == 30 || op == 38 || op == 39 || op == 40 || op == 41 || op == 42 || op == 43 || op == 44 || op == 45);
        const bool skip = (op == 31 /*dcl*/ || op == 81 /*def*/ || op == 82 /*defi*/ || op == 83 /*defb*/ || op == 47 /*defb*/ || op == 48 /*defi*/);
        if (!skip) {
            uint32_t span = 1;   // сколько регистров занимает матричный источник
            if (op == 20 || op == 22) span = 4; else if (op == 21 || op == 23) span = 3; else if (op == 24) span = 2;
            const bool matrixOp = span > 1;
            size_t j = 1;
            if (!noDst && len >= 1) { if (t[i + j] & 0x2000u) ++j; ++j; }   // dst (+ относительная адресация редко)
            int srcIndex = 0;
            while (j <= len) {
                const uint32_t p = t[i + j];
                const uint32_t type = ((p >> 28) & 0x7u) | ((p >> 8) & 0x18u);
                const uint32_t idx = p & 0x7FFu;
                const bool rel = (p & 0x2000u) != 0;
                if (type == 2 /*D3DSPR_CONST*/ && !rel) {
                    const uint32_t n = (matrixOp && srcIndex == 1) ? span : 1;
                    for (uint32_t k = 0; k < n; ++k) if (idx + k < 4) mask |= 1u << (idx + k);
                }
                ++srcIndex;
                j += rel ? 2 : 1;
            }
        }
        i += len + 1;
    }
    return 0xFFFFFFFFu;
}
inline bool VsUsesSceneMatrix(const uint32_t* t) { const uint32_t m = ScanVsConstMask(t); return m != 0xFFFFFFFFu && (m & 0xF) == 0xF; }
}  // namespace mevr
