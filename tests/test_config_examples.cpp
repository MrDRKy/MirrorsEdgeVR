#include "harness.hpp"
#include "../tools/config_diagnostics.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
TEST(config_example_actual_file_has_no_warnings_and_all_keys) {
    auto path = std::filesystem::path(__FILE__).parent_path().parent_path() / "config/mevr.ini.example";
    std::ifstream f(path, std::ios::binary); CHECK(f.good());
    std::string s((std::istreambuf_iterator<char>(f)), {});
    auto r = mevr::ParseConfig(s); CHECK(r.warnings.empty());
    const char* keys[] = {"snap_turn", "snap_angle_deg", "smooth_turn_deg_s", "stick_deadzone", "fps_cap", "body_follow", "cutscene_translate_follow", "render_scale", "uu_per_meter", "log_max_kb", "move_relative_to_head"};
    for (auto k : keys) CHECK(s.find(std::string(k) + "=") != std::string::npos);
    CHECK_NEAR(r.cfg.uu_per_meter, 100, 0.001); CHECK(r.cfg.body_follow); CHECK(!r.cfg.snap_turn);
}
TEST(config_diagnostics_unknown_range_invalid_are_distinct) {
    auto r = mevr::ParseConfig("unknown=1\nsnap_angle_deg=1000\nfps_cap=oops\nsnap_turn=what\nbroken\n");
    CHECK(r.warnings.size() == 5);
    const char* phrases[] = {"Неизвестный", "вне диапазона", "некорректное число", "true/false", "без знака"};
    for (size_t i = 0; i < 5; ++i) CHECK(mevr::ConfigWarningRussian(r.warnings[i]).find(phrases[i]) != std::string::npos);
    CHECK_NEAR(r.cfg.snap_angle_deg, 90, 0.001); CHECK(r.cfg.fps_cap == 72);
}
