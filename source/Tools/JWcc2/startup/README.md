# JWcc2 MASM startup modules

These modules provide a small executable entry point for MASM output that defines a C-style `main(int argc, char **argv)`. They do not link or initialize the C runtime. Assemble only the file matching the target and object format.

The command examples below assume the current directory is `source/Tools2/JWcc2/startup`; otherwise use full paths to the `.asm` files. MASM resolves source paths relative to its current working directory.

| File | Target | Entry | Command-line source |
| --- | --- | --- | --- |
| `dos16.asm` | 16-bit real-mode DOS, OMF/MZ | `Dos16Startup` (the MASM `END` entry) | DOS PSP command tail |
| `win16.asm` | 16-bit Windows GUI (Win16) | `WinMain` | Win16 `lpCmdLine` parameter |
| `win32.asm` | 32-bit Windows PE, x86 | `JWcc2Win32Startup` | `GetCommandLineA` |
| `win64.asm` | 64-bit Windows PE, x64 | `JWcc2Win64Startup` | `GetCommandLineA` |

Windows 32-bit and 64-bit use the same startup for console and GUI executables. Select `/SUBSYSTEM:CONSOLE` or `/SUBSYSTEM:WINDOWS` at link time. A GUI-subsystem program still receives the Windows command line and `main` arguments, but does not get a console automatically. Win16 is GUI-only. There is no native 32- or 64-bit real-mode DOS target, and Win16 executables cannot run on 64-bit Windows.

## 16-bit DOS

Assemble with a MASM version that supports 16-bit OMF output (`/omf`) and link with a DOS MZ linker. `dos16.asm` declares the DOS module entry through `END Dos16Startup`; include this object with the JWcc2 `-m16` object. The startup obtains `argv[0]` from the DOS environment block and parses the PSP tail. Quotes group whitespace and are removed; backslashes are ordinary characters. The PSP tail is limited to 127 bytes. The startup supports up to 64 command-line arguments in addition to `argv[0]`.

## 16-bit Windows

`win16.asm` is for a Win16 GUI executable and a Win16-capable OMF linker/import library. Link `WinMain` as the application entry and resolve the `GetModuleFileName` import from the Win16 KERNEL library. It obtains `argv[0]` from that API and parses the `lpCmdLine` argument using quote-delimited whitespace grouping. The fixed argument buffers assume the Win16 command-line limit (at most 127 bytes) and support up to 64 arguments in addition to `argv[0]`.

Win16 linkers and runtimes use historical conventions that differ from PE linkers; this source was assembled with current MASM in 16-bit OMF mode, but executable linking requires a compatible Win16 toolchain.

## 32-bit Windows

From an x86 Visual Studio developer command prompt, assemble `win32.asm` with `/coff`. Link it with the object containing `main`, `kernel32.lib`, and the custom entry point. The MASM C model decorates the entry as `_JWcc2Win32Startup` and the C function as `_main`.

```text
ml /nologo /c /coff /Fo win32-startup.obj win32.asm
link /nologo /machine:x86 /subsystem:console /entry:_JWcc2Win32Startup win32-startup.obj program.obj kernel32.lib
```

Use `/subsystem:windows` instead for a GUI-subsystem executable.

## 64-bit Windows

From an x64 Visual Studio developer command prompt, assemble `win64.asm` with `ml64` and link with the object containing `main`, `kernel32.lib`, and the custom entry point.

```text
ml64 /nologo /c /Fo win64-startup.obj win64.asm
link /nologo /machine:x64 /subsystem:console /entry:JWcc2Win64Startup win64-startup.obj program.obj kernel32.lib
```

Use `/subsystem:windows` instead for a GUI-subsystem executable.

## Argument and runtime contract

The Windows modules read the ANSI command-line string returned by `GetCommandLineA` and construct a null-terminated `argv` array. The executable name is parsed separately as in the Microsoft CRT; subsequent arguments use the CRT backslash-before-quote and doubled-quote rules. The string encoding is the active Windows ANSI code page. The static buffers cover the Windows command-line limit (32,767 characters). DOS and Win16 use their respective OS-provided command-line formats rather than Windows CRT parsing.

Each startup calls `main(argc, argv)` using the target C ABI and terminates the process using the return value from `main` (DOS interrupt 21h on DOS; `ExitProcess` on Win32/Win64; the `WinMain` return value on Win16). These files only establish entry, arguments, and exit status; they do not supply standard-library functions referenced by the C program. Link the required libraries separately, and do not also select a CRT startup entry.