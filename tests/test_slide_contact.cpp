#include "harness.hpp"
#include "../core/fist_strike.hpp"
using namespace mevr;
TEST(slide_contact_far_does_not_fire) { CHECK(!SlideContactDue(300, 55, 0.4)); }
TEST(slide_contact_touching_fires_after_min_delay) { CHECK(SlideContactDue(60, 55, 0.2)); CHECK(!SlideContactDue(60, 55, 0.05)); }
TEST(slide_contact_inside_capsule_fires) { CHECK(SlideContactDue(38, 55, 0.3)); }
TEST(slide_contact_bad_numbers_do_not_fire) { CHECK(!SlideContactDue(NAN, 55, 0.3)); CHECK(!SlideContactDue(40, INFINITY, 0.3)); }
