#pragma once
// Витнес [fpsdist] пробы пейсинга (спека ME_FPS_PHASELOCK_2026_11_22): распределение интервалов
// Present (мс) и числа публикаций views хоста между Present'ами. Чистая логика без Windows:
// вызывающий код подаёт интервал и дельту frame_id хоста, Take() отдаёт снимок окна и сбрасывает его.
// Интерпретация: pubs=0 — хост не успел опубликовать, покажет повтор; 1 — идеальный 1:1;
// 2+ — игра отстала/волна рассинхрона фаз свободнобегущего лимитера.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mevr {

struct FpsDist {
    static constexpr int kCap = 512;   // ~7 с при 72 Гц

    struct Snap {
        int n = 0;
        double p50 = 0, p95 = 0, max = 0;
        uint32_t pub0 = 0, pub1 = 0, pub2 = 0, pubMax = 0;
        bool empty() const { return n == 0; }
    };

    void Add(double intervalMs, uint32_t viewsPubs) {
        iv[head] = intervalMs;
        head = (head + 1) % kCap;
        if (n < kCap) ++n;
        if (viewsPubs == 0) ++pub0;
        else if (viewsPubs == 1) ++pub1;
        else ++pub2;
        if (viewsPubs > pubMax) pubMax = viewsPubs;
    }

    Snap Take() {
        Snap s;
        s.n = n; s.pub0 = pub0; s.pub1 = pub1; s.pub2 = pub2; s.pubMax = pubMax;
        if (n > 0) {
            double tmp[kCap];
            for (int i = 0; i < n; ++i) tmp[i] = iv[(head + kCap - n + i) % kCap];   // порядок прихода
            std::sort(tmp, tmp + n);
            s.p50 = Rank(tmp, n, 0.50);
            s.p95 = Rank(tmp, n, 0.95);
            s.max = tmp[n - 1];
        }
        n = 0; head = 0; pub0 = pub1 = pub2 = 0; pubMax = 0;
        return s;
    }

private:
    static double Rank(const double* sorted, int n, double p) {   // nearest-rank: idx = ceil(p*n)-1
        const int idx = (int)std::ceil(p * n) - 1;
        return sorted[idx < 0 ? 0 : (idx > n - 1 ? n - 1 : idx)];
    }
    double iv[kCap] = {};
    int head = 0, n = 0;
    uint32_t pub0 = 0, pub1 = 0, pub2 = 0, pubMax = 0;
};

}  // namespace mevr
