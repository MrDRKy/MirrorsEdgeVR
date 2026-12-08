// Build-time subsystem boundary: these value-only headers must remain usable
// without host/game platform APIs. This TU is built by run_tests.ps1 on x64/x86.
#include "../core/drive_core.hpp"
#include "../core/sniper_laser.hpp"
#include "../core/nav_arrow.hpp"
#include "../core/arm_ik.hpp"
#include "../core/arm_owner.hpp"
#include "../core/arm_ik_visual.hpp"
#include "../core/tutorial_map.hpp"
#include "../core/pose_tracking.hpp"
#include "../core/gesture_bridge.hpp"
#include "../core/session_record.hpp"
#include "../core/trace_world.hpp"
#include "../core/vr_menu.hpp"
#include "../core/arm_phase.hpp"
#include "../core/me_arm_pose.hpp"
#include "../core/arm_scale.hpp"
#if defined(_WINDOWS_) || defined(_D3D9_H_) || defined(__d3d11_h__) || defined(XR_VERSION_1_0)
#error Pure_core_must_not_import_Windows_D3D_or_OpenXR_backends
#endif

#include "../core/pose_sample_clock.hpp"

#include "../core/controller_arm.hpp"
#include "../core/tutorial_hint_visibility.hpp"
#include "../core/native_menu.hpp"
#include "../core/tutorial_trace.hpp"
