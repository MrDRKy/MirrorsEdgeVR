#include "harness.hpp"
#include "../core/barge_glass.hpp"

TEST(glass_mesh_name_matches_glas_case_insensitive) {
    CHECK(mevr::IsGlassMeshName("SLCWindowGlas01b"));
    CHECK(mevr::IsGlassMeshName("M_SP01_SLCWindowGlass_01"));
    CHECK(mevr::IsGlassMeshName("SPT_SLCWindowGlas02b_Arc0"));
    CHECK(mevr::IsGlassMeshName("sm_glass_door"));
    CHECK(!mevr::IsGlassMeshName(""));
    CHECK(!mevr::IsGlassMeshName(nullptr));
}

TEST(glass_mesh_name_rejects_doors_and_neutral_names) {
    CHECK(!mevr::IsGlassMeshName("SPT_DoorMetal01"));
    CHECK(!mevr::IsGlassMeshName("DoorBarge"));
    CHECK(!mevr::IsGlassMeshName("InterpActor_36"));
    CHECK(!mevr::IsGlassMeshName("M_Concrete_Wall"));
    // «Галерея» и прочие слова с «gal» не должны считаться стеклом: ищем подстроку «glas».
    CHECK(!mevr::IsGlassMeshName("M_Gallery_Floor"));
}
