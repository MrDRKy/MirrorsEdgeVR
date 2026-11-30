#include <string>
#include "../core/config.hpp"
#include "harness.hpp"
using namespace mevr;

TEST(config_empty_gives_defaults_without_warnings) {
    auto r = ParseConfig("");
    Config d;
    CHECK(r.warnings.empty());
    CHECK(r.cfg.snap_turn == d.snap_turn);
    CHECK_NEAR(r.cfg.snap_angle_deg, d.snap_angle_deg, 1e-6);
    CHECK(r.cfg.fps_cap == 72);
    CHECK(r.cfg.body_follow);
}
TEST(config_comments_whitespace_crlf) {
    auto r = ParseConfig("; comment\r\n# other\r\n  snap_turn = 1  \r\nsnap_angle_deg=45\r\n");
    CHECK(r.cfg.snap_turn);
    CHECK_NEAR(r.cfg.snap_angle_deg, 45, 1e-6);
    CHECK(r.warnings.empty());
}
TEST(config_invalid_value_falls_back_with_warning) {
    auto r = ParseConfig("snap_turn=abc\nsnap_angle_deg=xyz\n");
    CHECK(!r.cfg.snap_turn);
    CHECK_NEAR(r.cfg.snap_angle_deg, 30, 1e-6);
    CHECK(r.warnings.size() == 2);
}
TEST(config_ranges_are_clamped) {
    auto r = ParseConfig("snap_angle_deg=500\nstick_deadzone=-1\nfps_cap=1000\nrender_scale=9\nuu_per_meter=1\nlog_max_kb=1\n");
    CHECK_NEAR(r.cfg.snap_angle_deg, 90, 1e-6);
    CHECK_NEAR(r.cfg.stick_deadzone, 0, 1e-6);
    CHECK(r.cfg.fps_cap == 144);
    CHECK_NEAR(r.cfg.render_scale, 2.0, 1e-6);
    CHECK_NEAR(r.cfg.uu_per_meter, 10, 1e-6);
    CHECK(r.cfg.log_max_kb == 64);
    CHECK(r.warnings.size() == 6);
}
TEST(config_unknown_key_warns_but_rest_applies) {
    auto r = ParseConfig("bogus=1\nsnap_turn=true\n");
    CHECK(r.cfg.snap_turn);
    CHECK(r.warnings.size() == 1);
}
TEST(config_duplicate_last_wins) {
    auto r = ParseConfig("fps_cap=60\nfps_cap=90\n");
    CHECK(r.cfg.fps_cap == 90);
}
TEST(config_bool_spellings) {
    CHECK(ParseConfig("snap_turn=ON\n").cfg.snap_turn);
    CHECK(ParseConfig("snap_turn=True\n").cfg.snap_turn);
    CHECK(!ParseConfig("body_follow=off\n").cfg.body_follow);
    CHECK(!ParseConfig("body_follow=0\n").cfg.body_follow);
    CHECK(!ParseConfig("body_follow=False\n").cfg.body_follow);
}
TEST(config_nan_rejected) {
    auto r = ParseConfig("stick_deadzone=nan\nsnap_angle_deg=inf\n");
    CHECK_NEAR(r.cfg.stick_deadzone, 0.15, 1e-6);
    CHECK_NEAR(r.cfg.snap_angle_deg, 30, 1e-6);
    CHECK(r.warnings.size() == 2);
}
TEST(config_binary_garbage_does_not_crash) {
    std::string g(4096, '\0');
    unsigned s = 12345;
    for (auto& c : g) { s = s * 1103515245u + 12345u; c = (char)(s >> 16); }
    auto r = ParseConfig(g);
    CHECK(r.cfg.fps_cap >= 30 && r.cfg.fps_cap <= 144);
    CHECK(r.cfg.log_max_kb >= 64);
}
