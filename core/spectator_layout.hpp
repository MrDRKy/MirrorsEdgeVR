#pragma once
// Спектатор-камера «раз в N кадров» (docs/specs/ME_SPECTATOR_FRAME_2026_10_25.md): план дублирования, панель спектатора, источник зеркала.
// Выключено = ровно прежние две половины кадра.
#include <cstdint>
#include <string>
namespace mevr {
struct PanelRect { int x = 0, y = 0, w = 0, h = 0; };
struct DupPanel { PanelRect r; int view = 0; };   // view: 0/1 — глаза, 2 — спектатор
enum class MirrorSource { RightEye, Spectator };

constexpr int kSpecAspectW = 16, kSpecAspectH = 9;

// Кадр спектатора: каждый N-й (N < 2 считается 2, иначе глаза пропадали бы каждый кадр); выключено — никогда.
inline bool IsSpecFrame(uint64_t frameNo, int every, bool modeOn) {
    if (!modeOn) return false;
    const uint64_t n = every < 2 ? 2u : (uint64_t)every;
    return frameNo % n == 0;
}
// Панель спектатора внутри вьюпорта игры: левая половина по ширине, 16:9, по центру по вертикали (высота ограничена вьюпортом).
inline PanelRect SpecRectFor(const PanelRect& was) {
    const int w = was.w / 2; int h = w * kSpecAspectH / kSpecAspectW; if (h > was.h) h = was.h;
    return {was.x, was.y + (was.h - h) / 2, w, h};
}
// Панели для дублирования draw. Обычный кадр — две половины вьюпорта (X = was.X + e*was.W/2, как в прежнем Dup);
// кадр спектатора с валидной камерой — одна панель спектатора; без камеры — обычные глаза.
inline int PlanDupPanels(const PanelRect& was, bool specFrame, bool specValid, DupPanel* out) {
    if (specFrame && specValid) { out[0] = {SpecRectFor(was), 2}; return 1; }
    const int pw = was.w / 2;
    for (int e = 0; e < 2; ++e) out[e] = {{was.x + e * pw, was.y, pw, was.h}, e};
    return 2;
}
inline MirrorSource ChooseMirror(bool specMode, bool haveSpecImage) { return specMode && haveSpecImage ? MirrorSource::Spectator : MirrorSource::RightEye; }
// Частота кадров спектатора из menu_host.txt ("host.spec_every = N", пишет меню хоста); нет строки/мусор -> fallback; результат в [2, 30].
inline int ParseSpecEvery(const std::string& text, int fallback) {
    int v = fallback; const std::string key = "host.spec_every";
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos); if (eol == std::string::npos) eol = text.size();
        if (text.compare(pos, key.size(), key) == 0) {
            size_t i = pos + key.size(); while (i < eol && (text[i] == ' ' || text[i] == '\t')) ++i;
            if (i < eol && text[i] == '=') {
                ++i; while (i < eol && (text[i] == ' ' || text[i] == '\t')) ++i;
                size_t e = i; long long n = 0; while (e < eol && text[e] >= '0' && text[e] <= '9' && e - i < 9) { n = n * 10 + (text[e] - '0'); ++e; }
                if (e > i) v = (int)n;
            }
        }
        pos = eol + 1;
    }
    return v < 2 ? 2 : (v > 30 ? 30 : v);
}
}  // namespace mevr
