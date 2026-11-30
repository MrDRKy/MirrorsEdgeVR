#pragma once

#include "../core/cine_modes.hpp"
#include "engine.hpp"
#include <vector>

namespace mevr_game {
class CineSceneLookup {
public:
    void Reset() {
        next_ = 0;
        actions_.clear();
    }

    void Index(EngineLink& engine) {
        auto& rf = engine.refl();
        if (!interp_) {
            const auto cls = rf.FindClass("SeqAct_Interp");
            if (!cls) return;
            for (const auto& m : rf.Members(cls)) {
                if (m.name == "bIsPlaying" && m.mask) {
                    playing_ = m.off;
                    playingMask_ = m.mask;
                }
                if (m.name == "InterpData" && m.size == 4) data_ = m.off;
            }
            if (!playingMask_ || !data_) return;
            interp_ = cls;
        }
        const uint32_t end = std::min(rf.NumObjects(), next_ + 2048u);
        for (; next_ < end; ++next_) {
            const auto object = rf.Obj(next_);
            if (object && rf.ClassOf(object) == interp_)
                actions_.push_back({next_, object});
        }
    }

    struct Match { std::string key; mevr::CineMode mode = mevr::CineInstalled; };

    static Match Find(const mevr::CineModes& rules, const std::string& key) {
        const auto canonical = mevr::CineModeKey(key);
        const auto found = rules.find(canonical);
        return found == rules.end() ? Match{} : Match{canonical, found->second};
    }

    Match Playing(EngineLink& engine, const mevr::CineModes& rules) const {
        auto& rf = engine.refl();
        Match result;
        for (const auto& entry : actions_) {
            uint32_t bits = 0, data = 0;
            if (rf.Obj(entry.index) != entry.object ||
                !rf.U32(entry.object + playing_, &bits) || !(bits & playingMask_) ||
                !rf.U32(entry.object + data_, &data) || !data) continue;
            const auto package = engine.MapRoot(data);
            const auto name = rf.InstanceName(data);
            if (package.empty() || name.empty()) continue;
            const auto owner = rf.InstanceName(rf.Outer(data));
            auto candidate = Find(rules, package + "." + owner + "." + name);
            if (candidate.key.empty()) candidate = Find(rules, package + "." + name);
            if (candidate.key.empty()) continue;
            if (!result.key.empty() && result.key != candidate.key) return {};
            result = std::move(candidate);
        }
        return result;
    }

private:
    struct Entry { uint32_t index, object; };
    std::vector<Entry> actions_;
    uint32_t interp_ = 0, next_ = 0, data_ = 0, playing_ = 0, playingMask_ = 0;
};
}
