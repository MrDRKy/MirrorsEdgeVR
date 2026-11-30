#include "harness.hpp"
#include "../core/mouse_scale.hpp"
using namespace mevr;
TEST(mouse_scale_identity_when_sizes_match) { CHECK(ScaleMouse(123, 3840, 3840) == 123); CHECK(ScaleMouse(0, 1920, 1920) == 0); }
TEST(mouse_scale_maps_window_to_frame) { CHECK(ScaleMouse(1280, 2560, 3840) == 1920); CHECK(ScaleMouse(2559, 2560, 3840) == 3838); CHECK(ScaleMouse(0, 2560, 3840) == 0); }
TEST(mouse_scale_downscale_and_bad_input) { CHECK(ScaleMouse(3000, 3840, 1920) == 1500); CHECK(ScaleMouse(50, 0, 3840) == 50); CHECK(ScaleMouse(50, 2560, 0) == 50); CHECK(ScaleMouse(-10, 2560, 3840) == -15); }
