# JarvisIDE Architecture Blueprint

## Purpose and Scope

Evolve the existing `JarvisIDE/JarvisIDE/JarvisIDE.vcxproj` into **Jarvis**, a Visual Studio 2026-inspired C++20 desktop IDE. Keep the application as one project registered in `source/Tools2/Tools2.slnx`; isolate implementation in `JarvisIDE/src/platform/`, `JarvisIDE/src/ui/`, and `JarvisIDE/src/core/`. This blueprint follows the requested desktop/ImGui scope, as confirmed by the user, over conflicting legacy JarvisIDE instructions describing a console-only, standard-library-only program.

This document is an architecture and delivery plan, not an implementation change. Do not modify sibling projects or their settings. Build the JarvisIDE project directly rather than building the entire solution. Preserve the existing Win32 and x64 configurations and verify both.

## Inspected Baseline

- `source/Tools2/Tools2.slnx` already registers `JarvisIDE/JarvisIDE/JarvisIDE.vcxproj` and declares `x86` and `x64` solution platforms.
- The project has Debug and Release configurations for Win32 and x64, C++20, Level 4 warnings, conformance mode, Windows subsystem settings, and Direct3D 11, DXGI, D3DCompiler, and WinHTTP link libraries.
- The project currently sets `OutDir` to `..\..\..\..\bin\tools\$(Configuration)\$(Platform)\` and `IntDir` to `..\..\..\..\bin\intermediate\$(ProjectName)\$(Configuration)\$(Platform)\`. The inspected JWasm2 project uses the same output layout.
- The project’s `ImportGroup Label="Shared"` is empty. It imports the optional Visual Studio per-user platform property sheet. No solution-wide `.props` import or root `vcpkg.json` was found in the inspected solution/project files; do not assume one exists.
- The project enables vcpkg manifest mode and selects `x86-windows` for Win32 and `x64-windows` for x64. `JarvisIDE/JarvisIDE/vcpkg.json` currently lists Dear ImGui with docking, Win32, and DX11 features plus nlohmann-json.
- `main.cpp` is currently the generated Win32 `wWinMain` window/message-loop template.

## Solution Integration

Keep `JarvisIDE.vcxproj` registered as the existing project in `Tools2.slnx`; do not add a second project or change sibling project entries. Keep the existing four project configurations and match solution platform naming: `Win32` is the Visual Studio platform name for x86, while `x64` is the 64-bit platform name.

Preserve the project’s current effective output layout:

- `$(OutDir)`: `..\..\..\..\bin\tools\$(Configuration)\$(Platform)\`
- `$(IntDir)`: `..\..\..\..\bin\intermediate\$(ProjectName)\$(Configuration)\$(Platform)\`

These are project-level values today, rather than values supplied by an observed shared solution property sheet. Keep them unchanged unless a later inspection establishes an actual solution-level property contract; do not modify sibling projects to centralize paths. The `Shared` import group is empty, so there is no shared `.props` sheet to depend on. If Jarvis later needs common IDE-specific settings, keep a property sheet under `JarvisIDE/` and import it only from this project; do not imply that a shared sheet already exists.

Continue using the project-local `JarvisIDE/vcpkg.json` in manifest mode, with `x86-windows` and `x64-windows` triplets as already configured. ImGui is required for the docking UI and Win32/DX11 backend; use only the libraries required by implemented functionality and update this manifest when a dependency is adopted. Keep native Windows libraries such as D3D11, DXGI, D3DCompiler, and WinHTTP in the JarvisIDE project's link settings. Do not move or duplicate dependency manifests at the solution root.

For every milestone, build the project file directly so no sibling project is needlessly rebuilt. Example invocations (run separately):

- `msbuild source/Tools2/JarvisIDE/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Debug /p:Platform=Win32`
- `msbuild source/Tools2/JarvisIDE/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Debug /p:Platform=x64`

Use the same direct-project form for Release in final matrix verification. Do not build `Tools2.slnx` as part of these milestones.

## Internal Architecture

Keep implementation and headers below `JarvisIDE/src/`, with dependencies flowing inward: `platform/` owns operating-system and graphics integration; `ui/` composes panels and presents state; `core/` exposes IDE services and does not depend on ImGui or window handles. Use narrow interfaces between layers so core services can be tested independently of the desktop shell.

### `src/platform/` — Win32 and DX11 shell

- Own process startup, DPI-aware Win32 window creation, message dispatch, resize/minimize handling, shutdown, and device-lost/error paths.
- Own the D3D11 device/context, DXGI swap chain, render-target lifecycle, frame timing, and presentation. Initialize and shut down the Dear ImGui Win32 and DX11 backends here.
- Convert OS input, file-open requests, and window events into UI-facing events. Keep Win32 handles and graphics resources in platform implementation types; do not expose them through core service interfaces.
- Run the UI/render loop on the window thread. Queue completion notifications from workers and consume them on that thread.

### `src/ui/` — IDE shell and Fluent-inspired theme

- Build the main menu/command bar and ImGui docking layout, with Visual Studio-inspired panels: solution/workspace explorer, editor tabs, output/build log, diagnostics, terminal/process status, and an AI assistant panel.
- Keep Fluent-inspired dark colors, typography, spacing, focus/selection states, and panel layout in theme and presentation modules; avoid duplicating theme constants across panels.
- Treat panels as views over core-owned state. Route commands through service interfaces and render diagnostic/build/LSP/assistant updates from snapshots or queued events; UI code must not directly own child processes or perform blocking file/network work.
- Persist layout and user preferences as versioned configuration data, with safe defaults if configuration is missing or malformed.

### `src/core/` — IDE services

- **File I/O/workspace:** Use filesystem-based workspace models and explicit encoding/error handling. Enforce file-size and allocation limits before reading; separate editor document state from persisted file contents and report failures as structured diagnostics.
- **Async process and MSBuild runner:** Launch tools with explicit executable/argument handling, working directory, and environment; capture stdout/stderr asynchronously, expose cancellation and exit status, and marshal output events to the UI thread. Never block the window loop waiting for a build or process.
- **clangd LSP client:** Manage clangd as a child process using stdio JSON-RPC framing. Track request IDs, document versions, initialize/shutdown state, cancellation, and process termination. Decode responses off the UI thread and publish typed diagnostics/completion/navigation events through core state.
- **WinHTTP AI assistant:** Isolate HTTP transport behind an assistant service. Use cancellable asynchronous requests, bounded request/response sizes, explicit timeouts, redacted logs, and user-provided credentials stored outside source control. Surface network and service errors without blocking rendering; never embed credentials in the executable or manifest.
- **Shared services:** Provide command, diagnostic/event, settings, and task-cancellation abstractions. Use RAII for handles and process resources, and make worker ownership and shutdown order explicit.

Platform and UI depend on core abstractions, while core remains independent of ImGui and Win32 rendering types. Platform-specific transports or process details are implementations behind core-facing service contracts; asynchronous completions enter a thread-safe queue and are applied by the UI thread.

## Dual-Platform Safety and Compiler Gates

Apply the same C++20 and warning/conformance requirements to Debug and Release for both Win32 and x64. Keep `/W4`, `/WX`, and `/permissive-` enabled for every configuration; fix warnings at their source rather than suppressing them broadly. The existing project already sets C++20, Level 4 warnings, and conformance mode; explicitly verify that the effective compiler command line includes `/permissive-` and `/WX` rather than assuming conformance mode alone provides every requested switch.

- Use pointer-width-safe Win32 APIs and types (`SetWindowLongPtrW`, `GetWindowLongPtrW`, `LONG_PTR`, `UINT_PTR`, and `uintptr_t`) when storing or recovering pointer-sized values. Never truncate a pointer through `LONG` or `int`.
- Keep file lengths and allocation calculations in appropriate unsigned size types; check arithmetic overflow and validate conversions to Win32 API widths such as `DWORD` before calling APIs. Do not treat file size as an `int`.
- On Win32, reject full-buffer reads above 50 MiB before allocating. Use streaming/chunked access or a clear diagnostic for larger files instead of attempting unsafe allocation. Keep reads, process output, LSP frames, and HTTP responses bounded on both architectures; x64 does not remove the need for limits.
- Guard all OS-resource operations with RAII and validate null handles, failed HRESULTs, process exit codes, and short/failed reads. Ensure any dependency selected through vcpkg resolves to the active architecture triplet.

Acceptance for platform safety requires successful direct builds for `Platform=Win32` and `Platform=x64` under the configured warning policy, with no pointer-width truncation, conversion-warning suppression, or unbounded x86 whole-file allocations in the architecture's implementation.

## Five Sequential Build-and-Verify Milestones

All builds below target `source/Tools2/JarvisIDE/JarvisIDE/JarvisIDE.vcxproj` directly, not `Tools2.slnx`. Use the same `msbuild` direct-project pattern at each milestone. Each milestone is a gate: fix build errors or warnings before beginning the next one.

1. **Win32/DX11 application shell.** Establish startup/shutdown ownership, the Win32 message loop, DPI/window behavior, D3D11 device and swap-chain lifecycle, and a minimal render frame. Build Debug for both `Platform=Win32` and `Platform=x64`; verify startup/render initialization is architecture-appropriate and all failures exit cleanly.
2. **Docking workspace and theme.** Integrate the Dear ImGui Win32/DX11 backends, docking layout, Fluent-inspired dark theme, and initial workspace/output panels. Build Debug for Win32 and x64; verify docking and resize/input handling without adding blocking work to the render loop.
3. **Workspace I/O and process runner.** Add bounded document/workspace reads, diagnostics, asynchronous child-process execution, cancellation, and MSBuild command/output presentation. Build Debug for Win32 and x64; verify size guards, output capture, exit status, cancellation, and UI-thread-safe updates.
4. **clangd and AI services.** Add clangd stdio JSON-RPC lifecycle and LSP event handling, then the cancellable WinHTTP assistant service with bounded payloads, timeouts, redacted logs, and external credential configuration. Build Debug for Win32 and x64; verify shutdown/cancellation paths and that the UI remains responsive while services are active.
5. **Hardening and full matrix acceptance.** Resolve all `/W4`, `/WX`, and `/permissive-` issues; validate x86 bounds and pointer-width safety; verify project-local dependency resolution and output separation; and smoke-test the complete application. Build all four configurations directly:

   - `msbuild source/Tools2/JarvisIDE/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Debug /p:Platform=Win32`
   - `msbuild source/Tools2/JarvisIDE/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Release /p:Platform=Win32`
   - `msbuild source/Tools2/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Debug /p:Platform=x64`
   - `msbuild source/Tools2/JarvisIDE/JarvisIDE.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64`

The final gate passes only when all four builds succeed without warning suppression, each executable/intermediate output stays in its configured platform/configuration-specific directory, and no sibling project or solution configuration was changed.
