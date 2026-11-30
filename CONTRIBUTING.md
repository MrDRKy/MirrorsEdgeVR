# Contributing

Install Visual Studio 2022 Build Tools with the C++ desktop workload, x86/x64 tools and a Windows SDK. From the repository root, build both components with:

```powershell
powershell -ExecutionPolicy Bypass -File .\build_all.ps1
```

Run the x86 and x64 core tests with:

```powershell
powershell -ExecutionPolicy Bypass -File .\run_tests.ps1
```

The lateral-stick cases use synthetic inputs; they do not reproduce a recorded headset session or establish physical controller behavior.

Keep pull requests focused. Explain the problem, the change and how it was tested, including any hardware or runtime limitations. Do not submit game files, personal information, logs or build outputs. Contributions must be compatible with the project's GPL-3.0 license; preserve existing third-party notices.
