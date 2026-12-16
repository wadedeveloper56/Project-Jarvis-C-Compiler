In Agent Mode, Copilot can compile all three projects with msbuild and execute dumptest.dll directly via vstest.console.exe after every milestone.


Milestone 1: Project Config & Win32/DX11 Docking Shell
```
Implement Milestone 1 from .copilot/plans/jarviside-architecture.md. Create JarvisIDE/.github/copilot-instructions.md and configure vcpkg.json (adding imgui[docking-experimental,win32-binding,dx11-binding] and nlohmann-json to the solution's manifest if present, or JarvisIDE/vcpkg.json). Update JarvisIDE\JarvisIDE.vcxproj for both Win32 and x64 to use /std:c++20, /W4, /permissive-, VcpkgEnableManifest, and link d3d11.lib and dxgi.lib while preserving parent solution $(OutDir) paths. Build a Win32 + DX11 ImGui docking shell (Jarvis IDE [x86] / [x64]). Run msbuild JarvisIDE\JarvisIDE.vcxproj /p:Configuration=Debug /p:Platform=Win32 and /p:Platform=x64 until both compile with zero warnings.
```

Milestone 2: File System & Solution Explorer
```
Implement Milestone 2 from .copilot/plans/jarviside-architecture.md. Create Jarvis::Core::FileSystemService in JarvisIDE/src/core/ using std::filesystem with a 50MB file-size safety check for x86 memory protection. Register all new files in JarvisIDE\JarvisIDE.vcxproj. Wire it to the Solution Explorer panel to browse folders (defaulting to opening the parent solution directory if desired), open files in central tabs, and save with Ctrl+S. Build and verify JarvisIDE\JarvisIDE.vcxproj for both Debug|Win32 and Debug|x64.
```

Milestone 3: C++ Code Editor & VS 2026 Fluent Theme
```
Implement Milestone 3 from .copilot/plans/jarviside-architecture.md. Integrate a C++ syntax-highlighted text editor widget into Jarvis's central document tabs with line numbers, active-line highlighting, unsaved * tab badges, and a Visual Studio 2026-inspired Fluent dark theme (Jarvis::UI::FluentTheme). Update JarvisIDE\JarvisIDE.vcxproj and verify both Win32 and x64 builds.
```

Milestone 4: Async Build Runner & clangd Intelligence
```
Implement Milestone 4 from .copilot/plans/jarviside-architecture.md. Build Jarvis::Core::ProcessRunner in JarvisIDE/src/core/ using Win32 pipes (CreateProcessW) to asynchronously execute MSBuild commands on solutions or projects and stream output to the Output panel. Add a lightweight JSON-RPC client for clangd (checking tools\x86\clangd.exe or tools\x64\clangd.exe via #ifdef _WIN64) to populate a live Error List panel. Update JarvisIDE\JarvisIDE.vcxproj and verify both Win32 and x64 builds.
```

Milestone 5: Embedded Jarvis AI Assistant (WinHTTP)
```
Implement Milestone 5 from .copilot/plans/jarviside-architecture.md. Add winhttp.lib to <AdditionalDependencies> for all platforms in JarvisIDE\JarvisIDE.vcxproj. Create Jarvis::Core::AIClient (async WinHTTP on std::jthread) and Jarvis::UI::AssistantPanel (right-docked chat panel with active-file context toggle, code block 'Copy' / 'Insert at Cursor' buttons, and x86-safe prompt truncation). Build and verify JarvisIDE\JarvisIDE.vcxproj for both Debug|Win32 and Debug|x64.
```
