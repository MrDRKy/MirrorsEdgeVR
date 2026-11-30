#include "harness.hpp"
#include "../core/zip_line.hpp"
#include <cmath>
#include <map>
#include <string>
namespace {
mevr::ZipLine Line(){mevr::ZipLine z;z.Set({{0,5,0},{10,4,0},{10,3,10}});return z;}
}
TEST(zip_line_geometry_length_position_and_direction) {
    auto z=Line();CHECK(z.set());CHECK(std::fabs(z.length()-(std::hypot(10.0,1.0)+std::hypot(10.0,1.0)))<1e-9);
    auto a=z.At(0);CHECK(a.x==0&&a.y==5);auto m=z.At(std::hypot(10.0,1.0));CHECK(std::fabs(m.x-10)<1e-6&&std::fabs(m.y-4)<1e-6);
    auto d=z.Dir(1.0);CHECK(d.x>0.99&&d.y<0);auto d2=z.Dir(z.length()-1);CHECK(d2.z>0.99);
    mevr::ZipLine e;e.Set({{0,0,0},{0,0,0}});CHECK(!e.set());mevr::ZipLine n;n.Set({{0,0,0},{NAN,1,1},{5,0,0}});CHECK(n.set()&&n.length()==5);
}
TEST(zip_line_nearest_point_and_advance_speeds_up_to_landing) {
    auto z=Line();double dist=0;const double s=z.Nearest(5,4.2,0.3,&dist);CHECK(s>4.9&&s<5.2);CHECK(dist<0.5);
    mevr::ZipParams pr;double ss=0,v=0;int k=0;bool end=false;for(;k<72*20&&!end;++k)end=mevr::ZipAdvance(z,pr,1.0/72,&ss,&v);
    CHECK(end);CHECK(v>=pr.minSpeed&&v<=pr.maxSpeed);CHECK(ss>=z.length()-pr.landing&&ss<z.length());
    double s2=0,v2=9;mevr::ZipAdvance(z,pr,1.0/72,&s2,&v2);CHECK(v2>9);                  // входная скорость выше минимальной сохраняется и растёт
}
TEST(zip_visup_resolves_per_map_with_native_spline_default) {
    // 17.11 Stormdrain_p: видимый трос стоит по нативному сплайну, глобальный visUp=0.35 поднимал линию хвата над
    // видимым тросом -> «снап к невидимому зиплайну над ним». Разрешение visUp: params_live (zip.visup.<карта> /
    // zip.visup) > таблица калибровок > 0 (нативный сплайн = истина, как в самой игре).
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(std::fabs(mevr::ZipVisUp("Stormdrain_p", {}, nan) - 0.0) < 1e-9);      // без калибровки — нативный сплайн
    CHECK(std::fabs(mevr::ZipVisUp("Escape_p", {}, nan) - 0.0) < 1e-9);          // 26.11: пользователь «выше, чем надо» — калибровка 0.35 снята
    CHECK(std::fabs(mevr::ZipVisUp("Escape_p", {{"Escape_p", 0.10}}, nan) - 0.10) < 1e-9);   // params_live per-map сильнее таблицы
    CHECK(std::fabs(mevr::ZipVisUp("Stormdrain_p", {}, 0.20) - 0.20) < 1e-9);    // глобальный zip.visup без записи по карте
    CHECK(std::fabs(mevr::ZipVisUp("Escape_p", {}, 0.20) - 0.20) < 1e-9);        // глобальный сильнее таблицы (явная настройка)
    CHECK(std::fabs(mevr::ZipVisUp("Tutorial_p", {}, nan) - 0.0) < 1e-9);        // туториал принят и на нативном сплайне (до 15.11)
}
