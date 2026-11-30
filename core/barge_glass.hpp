#pragma once
// Классификация «стекло» для целей удара (Barge/автопинок). Задача 19.11:
// стекло должно биться только руками, автопинок ногой по стеклу не запускается.
// Спека: docs/specs/ME_GLASS_HANDS_ONLY_2026_11_19.md
#include <cctype>
#include <cstring>
namespace mevr {
// Имя меша стеклянного актёра содержит «glas» без учёта регистра
// (архетипы SPT_SLCWindowGlas01b/02b и их меши). Слов с «gal» без «s» не трогаем.
inline bool IsGlassMeshName(const char* mesh) {
    if (!mesh) return false;
    for (const char* p = mesh; p[0] && p[1] && p[2] && p[3]; ++p) {
        if (std::tolower((unsigned char)p[0]) == 'g' && std::tolower((unsigned char)p[1]) == 'l'
            && std::tolower((unsigned char)p[2]) == 'a' && std::tolower((unsigned char)p[3]) == 's')
            return true;
    }
    return false;
}
} // namespace mevr
