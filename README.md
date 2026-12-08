# Mirror's Edge VR

Mirror's Edge (2008) full-body VR mod by MrDRKy.

Unofficial fan mod, not affiliated with EA or DICE. Requires a legal copy of the game. No game files included.

## Requirements

- Windows 10 or 11, a PC VR headset and an OpenXR runtime.
- A legal copy of Mirror's Edge (2008).
- ViGEmBus, for virtual gamepad input.
- Microsoft Visual C++ Redistributable for x64.

Quest 3 with Link or Air Link using the Meta runtime has been tested. Steam Link with SteamVR and Air Link with SteamVR have also been tested on Quest 3. Virtual Desktop is expected to work but is still being tested; other headsets have not yet been tested.

## Installation

1. The release includes the ViGEmBus driver and Visual C++ x64 runtime. During installation, approve the Windows prompts if they are missing. If installation is cancelled, run the installers from the redist folder.
2. Download `MirrorsEdgeVR-v*.zip` from [GitHub Releases](https://github.com/MrDRKy/MirrorsEdgeVR/releases) and extract it into a permanent folder (not Downloads or a temporary folder).
3. Run `MirrorsEdgeVR.exe`. It finds the game (Steam, EA or GOG; otherwise pick the folder) — press **Install**, then **Play**. A desktop shortcut is created.
4. Start your OpenXR runtime first (Meta Quest Link / Air Link, SteamVR or Virtual Desktop), then press **Play**.

**Windows SmartScreen** may say "Windows protected your PC" because the launcher is not code-signed. Click **More info → Run anyway**. Check that the ZIP's SHA-256 matches the one in the release notes.

**Updates:** the launcher can check GitHub for new versions (**Check for updates**, or the "check on launch" option) and update in place. Nothing is downloaded without your click.

**Uninstall:** press **Uninstall** in the launcher. It restores the game files the mod changed.

The source tree does not contain the release binaries. Build them first if installing from source.

## Controls and features

Move with the stick; swing your arms to run and swing to jump. Crouch to slide and roll on landing. Use your hands on bars, ladders, ledges, balance beams, pipes, valves, glass and ziplines. Punch, kick and disarm enemies in the tutorial. The mod shows your body, legs and tracked hands with finger movement and haptics. Use the VR panel's laser for the game's menus, press X on the left controller for mission objectives, press B for a red arrow pointing to your goal, hold any trigger to skip a cutscene, and use the separate Reaction Time button. The tutorial recognizes VR movements.

Wall climbing, weapons and two-handed grips, cutscene modes, VR settings, height calibration and spectator mode are experimental. Individual scenes and devices may need further testing.

## Known issues

- Automatic sliding on slopes does not work. Some ziplines, including one in Stormdrain, may be difficult to grab; tutorial grips may release.
- Jumps, slides or landing rolls can occasionally be missed, and the player can remain crouched. Doors can be unreliable.
- VR Settings can disappear; recalibration, frame-rate limit and render scale are not available there. Height calibration can disturb hand poses.
- Wallrun jumps may go forward instead of away from the wall. The game may rotate the camera in some scenes. Moving platforms can cause problems.
- Hands can pass through walls, running can cause frame-rate drops, and some decals appear in only one eye. Seated mode is not available.
- Hands can render black with some graphics settings. The launcher temporarily adjusts the game's graphics settings while you play (including motion blur off) and restores them afterwards.
- Arm-swing running can stop working in a few places; we are looking for them — please report where it happened.
- "Play in English" changes the game's language in the registry, so Windows asks for administrator permission once. Unticking it restores your original language.
- Without ViGEmBus the stick and buttons do nothing.

## Report a problem

Open an [issue](https://github.com/MrDRKy/MirrorsEdgeVR/issues/new/choose) with your headset, connection (Link / Air Link / Steam Link / Virtual Desktop), the level, what you did, what you expected and what happened.

To attach diagnostics: in the full VR menu, open the **VR** tab and choose **Save diagnostics** (in this beta the button is still labelled in Russian: «Сохранить диагностику»). This entry is hidden in settings-only mode. The menu reports whether the save succeeded and names the folder. Attach that folder from `%LOCALAPPDATA%\MeVR\diagnostics\` to your report, along with the level, what you did, what you expected and what happened. Review the files before sharing. If saving fails, attach `%LOCALAPPDATA%\MeVR\mevr.log` and `%LOCALAPPDATA%\MeVR\mevr_host.log` manually if they exist. The host and game DLL build timestamps are diagnostic markers, not release versions.

## Build from source

For the release ZIP, put the official [ViGEmBus 1.22.0 installer](https://github.com/nefarius/ViGEmBus/releases/tag/v1.22.0) and [Microsoft VC++ x64 installer](https://aka.ms/vs/17/release/vc_redist.x64.exe) in `redist/` under their original names. `Build-Release.ps1` verifies their pinned SHA-256 values before including them. Microsoft permits redistribution subject to the Visual Studio license terms. The source archive does not include these installers.

Install Visual Studio 2022 Build Tools with the C++ desktop workload, x86/x64 tools and a Windows SDK. From the root of this source tree run:

```powershell
powershell -ExecutionPolicy Bypass -File .\build_all.ps1
```

Run the x86 and x64 tests with `powershell -ExecutionPolicy Bypass -File .\run_tests.ps1`. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License and support

This project is licensed under GPL-3.0; see [LICENSE](LICENSE) and [NOTICE](NOTICE) for third-party notices.

Follow [VR-ness | MrDRK on YouTube](https://www.youtube.com/channel/UCkByDCkfDbI4nD3qOif7-sQ).

## Support My Vision for VR

**More movement. Fewer buttons. Deeper immersion.**

I want to create VR experiences where physical movement, natural interactions, and the freedom to use your whole body are at the core of gameplay.

<p align="center">
  <a href="https://boosty.to/mrdrky"><img alt="Support me on Boosty" src="https://img.shields.io/badge/Support%20me%20on-Boosty-F15F2C?style=for-the-badge"></a>
  &nbsp;
  <a href="https://app.lava.top/mrdrky"><img alt="Donate via Lava.top" src="https://img.shields.io/badge/Donate%20via-Lava.top-1F3A93?style=for-the-badge"></a>
</p>

<p align="center">
  <b>Boosty</b> — follow my work and become a supporter · <b>Lava.top</b> — make a one-time donation
</p>

Support my current and future VR projects.
