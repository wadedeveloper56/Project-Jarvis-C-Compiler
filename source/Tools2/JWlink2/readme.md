# JWlink2 Usage and Caveats

`JWlink2` is a command-line linker for 16-bit OMF inputs and 32-bit/64-bit COFF inputs. It can emit flat binaries, DOS MZ, Windows NE, PE32, and PE32+ images. This guide describes the behavior currently implemented in this workspace; known gaps are summarized in [`missing-features.md`](missing-features.md).

## Basic syntax

```text
JWlink2.exe <input.obj|input.lib|input.def> [options]
```

Use `/OUT:<path>` to select the output file. A target format or machine is generally required to select the intended output. Switch names are case-insensitive. Paths containing spaces should be quoted for the command shell.

Inputs are selected by extension and file contents: `.OBJ` files are parsed as COFF or OMF according to their magic, `.LIB` files as COFF archives or OMF libraries according to their archive signature, and `.DEF` files as module definition files. A definition file may be supplied using `/DEF:<path>` or as an input file.

## Target selection

| Switch | Current behavior |
| --- | --- |
| `/MACHINE:X86`, `/MACHINE:I386` | Selects PE32 output. |
| `/MACHINE:X64`, `/MACHINE:AMD64` | Selects PE32+ output. |
| `/PE32` | Alias that selects x86 PE32. |
| `/PE32+` | Alias that selects x64 PE32+. |
| `/MACHINE:I86` | Selects the 16-bit machine; defaults to FLAT16 if no other format is selected. |
| `/MACHINE:DOS` | Selects DOS MZ output. |
| `/MACHINE:NE16` | Selects Windows NE output. |
| `/FLAT16`, `/FLAT32`, `/FLAT64` | Selects a flat raw binary of the named width. |

When no format is selected, the driver chooses PE32 for `/MACHINE:X86`, PE32+ for `/MACHINE:X64`, and FLAT16 otherwise. Specify the target explicitly rather than relying on input-object architecture to choose the output format. `/OUT:<path>` is required.

## Common options

- `/SUBSYSTEM:CONSOLE`, `/SUBSYSTEM:WINDOWS`, `/SUBSYSTEM:NATIVE` select the subsystem where applicable. PE console and GUI images use subsystem values 3 and 2; native images use 1.
- `/DLL` creates a DLL image. Use `/DEF:<file>` to provide its `EXPORTS` list.
- `/DRIVER` selects native driver output; `/DRIVER:WDM` also sets the WDM driver flag. Supply `/OUT:<file>.sys` to choose a `.sys` filename; the extension is not automatically added.
- `/ENTRY:<symbol>` selects the entry symbol explicitly.
- `/BASE:<hex-address>` sets the PE image base. The value is parsed as hexadecimal, with or without a `0x` prefix.
- `/IMPLIB:<file>` requests an import library.
- `/PADBSS` asks flat output to include trailing `.bss` storage.
- `/WX` treats warnings as errors. `/NOWARN:<number>` suppresses a warning code; a `JWL` prefix is accepted, for example `/NOWARN:JWL3001`.

## Examples

Console PE32+ executable:

```text
JWlink2.exe app.obj /MACHINE:X64 /SUBSYSTEM:CONSOLE /OUT:app.exe
```

GUI PE32 executable with an explicit x86 entry symbol:

```text
JWlink2.exe app32.obj /MACHINE:X86 /SUBSYSTEM:WINDOWS /ENTRY:_WinMain@16 /OUT:app32.exe
```

PE32+ DLL and COFF import library (the definition file must contain at least one valid export):

```text
JWlink2.exe plugin.obj /MACHINE:X64 /DLL /ENTRY:DllMain /DEF:plugin.def /IMPLIB:plugin.lib /OUT:plugin.dll
```

WDM driver:

```text
JWlink2.exe driver.obj /MACHINE:X64 /DRIVER:WDM /ENTRY:DriverEntry /OUT:driver.sys
```

16-bit flat binary:

```text
JWlink2.exe boot.obj /MACHINE:I86 /FLAT16 /OUT:boot.bin
```

DOS MZ executable from 16-bit OMF input:

```text
JWlink2.exe dosapp.obj /MACHINE:DOS /OUT:dosapp.exe
```

Windows NE executable:

```text
JWlink2.exe win16.obj /MACHINE:NE16 /SUBSYSTEM:WINDOWS /OUT:win16.exe
```

## Entry-point behavior

`/ENTRY:` takes precedence. Without it, current default symbol selection is limited to the names implemented by the linker: `main`/`_main`, `WinMain`/`_WinMain@16`, `DllMain`/`_DllMainCRTStartup`, and driver entry/proc candidates (`DriverEntry`, `_DriverEntry@8`, `DriverProc`, `_DriverProc@8`). Symbol spelling and x86 decoration matter. The documented CRT startup, wide-character startup, and `GsDriverEntry` alternatives are not currently inferred; use `/ENTRY:` for those inputs.

A PE driver without a recognized entry point fails with `JWL5004`. NE driver output requires both `DriverProc` and `WEP`.

## Import libraries and exports

DLL and driver outputs with `.DEF` exports automatically create a companion `.lib` next to the output; `/IMPLIB:<file>` selects an explicit path instead. PE32/PE32+ DLLs and drivers produce COFF short-import libraries, while NE DLLs produce OMF `IMPDEF` libraries. NE drivers automatically produce an OMF library for their standard `DriverProc` and `WEP` exports. PE import-library generation requires a non-empty `EXPORTS` list in a `.DEF` file.

PE imports are emitted from imported-symbol metadata in input objects or short-import libraries. Flat and DOS MZ outputs reject dynamic imports with `JWL3006`. Use COFF import libraries for PE targets and OMF import libraries for NE targets.

## Flat, DOS, and NE notes

- Flat output contains raw code/data without file headers or a runtime relocation table. Interior `.bss` storage is zero-filled; trailing `.bss` is omitted unless `/PADBSS` is used. A lowercase `.com` output extension triggers the `0xFF00`-byte size limit.
- DOS MZ output is paragraph-aligned and emits `segment:offset` relocation entries. Use 16-bit OMF inputs for this target.
- NE output supports GUI (`/SUBSYSTEM:WINDOWS`) and console/WindowCompat (`/SUBSYSTEM:CONSOLE`) modes. NE driver output requires both `DriverProc` and `WEP`; its driver segments are emitted fixed and preloaded.

## Caveats

- **Choose compatible switches.** Conflict detection is incomplete: repeated or contradictory target/subsystem switches may overwrite earlier option state or be handled inconsistently. Do not combine `/PE32` with `/MACHINE:X64`, or `/DRIVER` with a Windows/console subsystem selection.
- **`/BASE` only affects PE output.** Flat output currently relocates against section offsets and does not apply the requested base; MZ and NE emitters also do not consume it. The FLAT16 `0x0100` origin is not applied automatically; provide explicit relocations/addresses as required by the input format.
- **PE base alignment is not checked.** PE32 bases are checked for 32-bit range, but unaligned `/BASE` values are not currently rejected.
- **`/IMPLIB` needs exports.** Without a valid non-empty `.DEF` `EXPORTS` list, import-library generation fails (typically `JWL5005`).
- **Relocation support is format- and type-specific.** Unsupported or out-of-range relocations fail with numbered diagnostics rather than being emitted as runtime fixups for every target format.
- **Drivers and kernel imports.** PE `.idata` is generated from generic COFF import metadata, but kernel imports such as `ntoskrnl.exe` and `hal.dll` have not yet received dedicated end-to-end coverage.
- **Diagnostics and exit status.** Diagnostics are formatted as `jwlink2 : <severity> JWL####: <message>` and written by the console wrapper to standard error. A failed parse, resolution, or emission returns a nonzero exit code. Relevant diagnostic codes are defined in `JWlink2/JWlink2Lib/include/jwlink2/diag/DiagCode.h`.

For confirmed omissions and additional verification gaps, see [`missing-features.md`](missing-features.md).

## Inspecting outputs

Use the Visual Studio tools to inspect generated PE images and COFF libraries:

```text
dumpbin /headers app.exe
dumpbin /exports plugin.dll
dumpbin /imports plugin.dll
dumpbin /archivemembers plugin.lib
dumpbin /linkermember:2 plugin.lib
```

PE checksums are generated by the linker and are validated by the JWlink2 tests.
