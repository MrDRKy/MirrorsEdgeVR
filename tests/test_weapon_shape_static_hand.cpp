#include "harness.hpp"
#include "../game/weapon_shape.hpp"
#include <cmath>
#include <thread>
using mevr_game::WeaponShape; using mevr::arm::V3;
// 30.10: статичная кисть с оружием при включённых весе и отдаче не должна смещаться в покое, а отдача не должна уводить ствол вбок (вперёд = -Y, право = +X).
TEST(shape_static_hand_stays_put_and_recoil_not_sideways) {
    for (int useOrg = 0; useOrg < 2; ++useOrg) for (int pn = 0; pn < 2; ++pn) {
        WeaponShape::sWeightOn = true; WeaponShape::sRecoilOn = true; WeaponShape::sSupportOn = false; WeaponShape::Reset(); WeaponShape::ClearOrigin();
        if (useOrg) { double o[3] = {2300, -3500, 5100}; WeaponShape::SetOrigin(o); }
        const V3 w0{2330, -3560, 5130}, f0{0.f, -0.98f, 0.2f}, n0 = pn ? V3{-1, 0, 0} : V3{0, 0.2f, 0.98f};
        double idle = 0, sumFx = 0; int n = 0;
        for (int i = 0; i < 100; ++i) {
            if (i == 40) WeaponShape::OnShot("TdWeapon_Pistol_Colt1911");
            V3 w = w0, f = f0, p = n0; WeaponShape::Apply(w, f, p, true);
            const double dp = std::sqrt(double(w.x - w0.x) * (w.x - w0.x) + double(w.y - w0.y) * (w.y - w0.y) + double(w.z - w0.z) * (w.z - w0.z));
            if (i < 40) idle = std::max(idle, dp); else { sumFx += f.x - f0.x; ++n; }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(idle < 0.05);
        CHECK(std::fabs(sumFx / n) < 0.01);
    }
    WeaponShape::sWeightOn = false; WeaponShape::sRecoilOn = false; WeaponShape::Reset();
}
