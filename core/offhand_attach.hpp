#pragma once
// Вторая рука на одноручном оружии (пистолет): кисть жёстко крепится к ведущей, пока держится грип и рука не ушла далеко. Прицел не затрагивается.
// Чистая логика: запоминаем положение/поворот опорной кисти в осях ведущей и дальше восстанавливаем их по ведущей. Единицы любые, одни и те же.
#include "weapon_math.hpp"
namespace mevr {
struct OffhandAttach {
    bool active = false; wpn::V3 relPos; wpn::Q relRot;
    void Capture(const wpn::Q& mainRot, const wpn::V3& mainPos, const wpn::Q& offRot, const wpn::V3& offPos) {
        using namespace wpn; relPos = Rotate(Conj(mainRot), offPos - mainPos); relRot = Normalize(Mul(Conj(mainRot), offRot)); active = true;
    }
    void Release() { active = false; }
    // Где должна быть опорная кисть при текущей ведущей
    void Place(const wpn::Q& mainRot, const wpn::V3& mainPos, wpn::Q* rot, wpn::V3* pos) const {
        using namespace wpn; *pos = mainPos + Rotate(mainRot, relPos); *rot = Normalize(Mul(mainRot, relRot));
    }
};
}  // namespace mevr
