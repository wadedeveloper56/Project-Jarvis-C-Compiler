# JWcc2 MASM startup modules

These modules provide a small executable entry point for MASM output that defines a C-style `main(int argc, char **argv)`. They do not link or initialize the C runtime. Assemble only the file matching the target and object format.

The command examples below assume the current directory is `source/Tools2/JWcc2/startup`; otherwise use full paths to the `.asm` files. MASM resolves source paths relative to its current working directory.

| File | Target | Entry | Command-line source |
| --- | --- | --- | --- |
| `dos16.asm` | 16-bit real-mode DOS, OMF/MZ | `Dos16Startup` (the MASM `END` entry) | DOS PSP command tail |
| `win16.asm` | 16-bit Windows GUI (Win16) | `WinMain` | Win16 `lpCmdLine` parameter |
| `win32.asm` | 32-bit Windows PE, x86 | `JWcc2Win32Startup` | `GetCommandLineA` |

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

