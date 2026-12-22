# DosEmulator

DosEmulator is the SDL2 front end for the emulator core in `EmulatorLib`. It runs supported DOS `.COM` and MZ `.EXE` images in an SDL window. The core library and SDL2 are linked statically; Windows system DLLs are still required.

## Build

1. Open `source/Tools2/Tools2.slnx` in Visual Studio 2026.
2. Select the `DosEmulator` startup project and choose a configuration/platform (Debug or Release; Win32 or x64).
3. Build and run. The emulator project uses the emulator-local `vcpkg.json` manifest with the `x86-windows-static` or `x64-windows-static` triplet, depending on platform. SDL2 must be installed for that triplet.

The executable is written to `bin/tools/<Configuration>/<Platform>/DosEmulator.exe` relative to the repository root.

## Run a DOS program

Pass the image path as the first argument. For example, from the repository root in PowerShell:

```powershell
& ".\bin\tools\Debug\x64\DosEmulator.exe" ".\path\to\program.com"
```

MZ executables can be passed the same way:

```powershell
& ".\bin\tools\Debug\x64\DosEmulator.exe" ".\path\to\program.exe"
```

The `.com` extension selects the COM loader; other extensions are treated as MZ executables. The image is loaded and executed by the emulator core. Without an image argument, the window opens with an empty video buffer; no DOS shell or command prompt is provided.

## Window controls

- **Escape** or closing the window: exit the emulator.
- **F1**: display the 80x25 text framebuffer.
- **F2**: display the Mode 13h framebuffer.
- **Keyboard input**: supported key-down events are forwarded to the guest's BIOS/DOS keyboard service. Input is queued; unsupported scan codes are ignored.

A guest BIOS video-mode request for Mode 13h automatically switches the display to the graphics framebuffer. The function keys can manually switch the displayed framebuffer.

## Current limitations

This is an early emulator, not a complete PC/BIOS/DOS implementation. Only the instruction, interrupt, and executable-loader subsets implemented by `EmulatorLib` are supported; unsupported instructions or services report an error. There is no interactive DOS shell, no CLI/headless execution mode, and no configurable instruction budget. VGA rendering supports a basic 80x25 text view and Mode 13h indexed framebuffer; it does not emulate the full VGA device or programmable DAC/font state. Keyboard input requires the SDL window and does not provide complete PC keyboard behavior.
