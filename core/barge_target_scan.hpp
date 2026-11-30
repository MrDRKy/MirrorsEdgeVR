#pragma once
// Порционный поиск ближайшей цели удара (дверь/стекло) без полного обхода за кадр.
// Контракт: docs/specs/ME_RED_DOORS_REGRESSION_2026_11_11.md, задача T-04F56B39.
//
// Дорогое здесь только чтение памяти игры, поэтому бюджет тратится на него:
//   1) сбор: обход массива объектов порциями, запоминаем (индекс, id) кандидатов;
//   2) замер: порциями читаем положение каждого кандидата в кэш.
// Выбор ближайшего считается по кэшу для ТЕКУЩЕЙ позиции игрока одной арифметикой,
// поэтому движение игрока не перезапускает проход (прежний прототип из-за этого
// не завершался при непрерывном беге). Победитель перед публикацией читается заново.
// Частичный результат не публикуется.
//
// Провайдер P:
//   bool     withinBudget();                         // мягкий лимит времени порции
//   uint32_t collect(uint32_t index);                // id кандидата или 0
//   bool     position(uint32_t index, uint32_t id, double out[3]); // false: объект заменён/не годится
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace mevr {
class BargeTargetScan {
public:
    struct Result { bool done = false; uint32_t target = 0; };

    void Reset() { active_ = false; entries_.clear(); cursor_ = 0; measuring_ = false; }

    // Одномерная обёртка для тестов.
    template<class P> Result Step(uint32_t owner, uint32_t world, uint32_t count, double x, unsigned budget, P& p) {
        const double pos[3] = {x, 0, 0};
        return StepAt(owner, world, count, pos, budget, p);
    }

    // budget — максимум чтений объектов за вызов. Возвращает done один раз за полный проход.
    template<class P> Result StepAt(uint32_t owner, uint32_t world, uint32_t count, const double* pos, unsigned budget, P& p) {
        if (!owner || !world || !pos || !budget) { Reset(); return {}; }
        // Смена игрока/мира или сжатие массива отменяют работу; рост массива попадёт в следующий проход.
        if (!active_ || owner_ != owner || world_ != world || count < end_) {
            Reset(); active_ = true; owner_ = owner; world_ = world; end_ = count;
        }
        unsigned used = 0;
        if (!measuring_) {
            while (budget && cursor_ < end_ && ((used & 31u) || p.withinBudget())) {
                const uint32_t i = cursor_++; --budget; ++used;
                if (const uint32_t id = p.collect(i)) entries_.push_back(Entry{i, id, {0, 0, 0}, false});
            }
            if (cursor_ == end_) { measuring_ = true; cursor_ = 0; }
            return {};
        }
        while (budget && cursor_ < entries_.size() && ((used & 31u) || p.withinBudget())) {
            Entry& e = entries_[cursor_++]; --budget; ++used;
            e.ok = Read(p, e);
        }
        if (cursor_ < entries_.size()) return {};
        // Кэш полон: выбор по текущей позиции. Победителя перечитываем; если он сдвинулся
        // или исчез, обновляем его запись и выбираем заново (не больше нескольких раз за кадр).
        for (int attempt = 0; attempt < kRecheck; ++attempt) {
            const int best = Nearest(pos);
            if (best < 0) { Reset(); return Result{true, 0}; }
            Entry& e = entries_[best];
            const Entry before = e;
            e.ok = Read(p, e);
            if (e.ok && e.pos[0] == before.pos[0] && e.pos[1] == before.pos[1] && e.pos[2] == before.pos[2]) {
                const Result r{true, e.id}; Reset(); return r;
            }
        }
        return {}; // цели двигаются быстрее перепроверки — дочитаем в следующем кадре
    }

private:
    struct Entry { uint32_t index, id; double pos[3]; bool ok; };
    static constexpr int kRecheck = 4;

    template<class P> static bool Read(P& p, Entry& e) {
        double v[3] = {0, 0, 0};
        if (!p.position(e.index, e.id, v)) return false;
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
        e.pos[0] = v[0]; e.pos[1] = v[1]; e.pos[2] = v[2];
        return true;
    }
    // Строгое «меньше»: при равенстве остаётся первый по порядку обхода.
    int Nearest(const double* pos) const {
        int best = -1; double bd = std::numeric_limits<double>::infinity();
        for (size_t k = 0; k < entries_.size(); ++k) {
            const Entry& e = entries_[k]; if (!e.ok) continue;
            const double dx = e.pos[0] - pos[0], dy = e.pos[1] - pos[1], dz = e.pos[2] - pos[2];
            const double d = dx * dx + dy * dy + dz * dz;
            if (d < bd) { bd = d; best = int(k); }
        }
        return best;
    }

    std::vector<Entry> entries_;
    uint32_t owner_ = 0, world_ = 0, end_ = 0, cursor_ = 0;
    bool active_ = false, measuring_ = false;
};
}
