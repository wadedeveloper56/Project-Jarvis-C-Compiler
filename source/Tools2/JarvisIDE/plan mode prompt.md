```
Inspect the existing Visual Studio 2026 solution structure and design a C++20 desktop IDE project named Jarvis (JarvisIDE/JarvisIDE.vcxproj) inspired by Visual Studio 2026 that compiles cleanly for both Win32 (x86) and x64.
Save the architectural blueprint to .copilot/plans/jarvis-ide-architecture.md covering:
1. Solution Integration: How JarvisIDE.vcxproj aligns with the parent solution's existing $(OutDir), $(IntDir), shared .props property sheets (if any), and vcpkg.json setup without altering sibling projects.
2. Internal Architecture: Clean separation inside JarvisIDE/src/ between platform/ (Win32/DX11 shell), ui/ (Dear ImGui docking panels, Fluent dark theme), and core/ (file I/O, async MSBuild/process runner, clangd LSP client, and WinHTTP AI assistant).
3. Dual-Platform Safety: Strict /W4 and /permissive- compliance across Win32 and x64, pointer-safe Win32 APIs, and x86 memory-bounded buffers.
4. 5 Sequential Milestones: Build-and-verify steps targeting JarvisIDE.vcxproj directly via msbuild for both Win32 and x64.Inspect the existing .vcxproj files first and ask any clarifying questions before generating the plan.

```