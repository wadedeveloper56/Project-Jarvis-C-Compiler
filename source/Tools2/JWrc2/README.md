# JWRC2

JWRC2 is a C++20 Windows resource compiler subsystem. It preprocesses and parses a supported subset of Windows `.rc` scripts, emits NE or PE `.res` files, and can bind those resources into supported NE, PE32, and PE32+ executables. It is not yet a complete drop-in replacement for Microsoft's `rc.exe`.

## Current capabilities

- **Command line:** Select the required output target (`ne`, `pe32`, or `pe64`), choose an output path, add include directories, and define preprocessor symbols. The executable is a thin front end to the `jwrc2lib` implementation.
- **Preprocessing:** Expand macros, process `#define`, `#undef`, `#include`, `#ifdef`, `#ifndef`, `#else`, and `#endif`, and accept `#pragma` lines. Includes can be searched relative to the source file and in `/i` directories. Source locations are retained for diagnostics.
- **Resource scripts:** Parse file-backed and raw resources, numeric and named identifiers/types, `EQU` constants, language settings, resource memory attributes, nested menus, dialogs and DIALOGEX, string tables, accelerators, and PE VERSIONINFO resources.
- **Resource output:** Write NE (Win16) and PE (PE32/PE32+) `.res` records. ICO/CUR files are expanded into image and group resources. NE output has byte-level regression coverage against Open Watcom WRC references for supported resource layouts, including several DIB color depths.
- **Executable binding:** Bind a compiled resource stream into an NE executable or append a `.rsrc` section to a PE32/PE32+ executable. The binder validates input ranges and rejects malformed structures rather than returning a partial image.
- **Diagnostics and tests:** Report source-positioned preprocessing, lexing, parsing, and writing errors. The Microsoft Native Unit Test suite covers CLI parsing, preprocessing, resource parsing and serialization, and synthetic NE/PE binding cases.

## Usage

Compile a resource script to a `.res` file (the default output replaces the input extension with `.res`):

```text
jwrc2 --target pe32 app.rc
```

Choose the output explicitly and add an include directory and a definition:

```text
jwrc2 --target pe64 /fo app.res /i include /d FEATURE=1 app.rc
```

Bind resources into an executable. With `--bind`, `/fo` names the bound executable output; the intermediate `.res` file is written beside the input `.rc` file:

```text
jwrc2 --target pe64 --bind app.exe /fo app-with-resources.exe app.rc
```

`/fo`, `/i`, and `/d` accept separate values or attached values (for example `/fo:app.res`, `/i=include`, `/d=FEATURE=1`). `/i` and `/d` may be repeated. Only one input `.rc` file is accepted. Help is shown with no arguments or a standalone `/?`, `-h`, or `--help` argument.

### Options

| Option | Behavior |
| --- | --- |
| `--target <ne\|pe32\|pe64>` | Required. Selects NE, PE32, or PE32+ resource output and binding format. |
| `/fo <file>` | Selects the `.res` output, or bound executable output when using `--bind`. |
| `/i <directory>` | Adds an include search directory; repeatable. |
| `/d <name>[=<value>]` | Defines a preprocessor symbol; the default value is `1`; repeatable. |
| `--bind <executable>` | Binds compiled resources into the specified existing executable. Specify `/fo` for the bound executable output; it must differ from the `.res` intermediate path. |
| `/r` | Accepted compatibility switch; currently has no additional effect. |
| `/v` | Accepted compatibility switch; currently has no additional effect. |
| `/?`, `-h`, `--help` | Displays usage when supplied by itself. |

The process returns `0` on success, `2` for command-line errors, and `1` for preprocessing, compilation, file, or binding errors.

## Current limitations

- The preprocessor does not implement general `#if`/`#elif` expression directives; unsupported directives produce diagnostics. `#pragma` is accepted but ignored.
- Resource-script syntax and dialog control coverage are a supported subset, not full RC-language compatibility. Unsupported dialog controls are diagnosed.
- VERSIONINFO is supported for PE output but is explicitly rejected for NE output. Win16 string entries and dialog control creation data have format-specific size limits.
- Binding does not replace or merge an existing PE resource directory; such images are rejected. The binder supports NE, PE32, and PE32+ inputs only.
- GUI executable build integration has not been completed; its target project is still unresolved.

## Project and test structure

- `JWrc2/` — console entry point; forwards process arguments to the library.
- `JWrc2Lib/` — CLI handling, preprocessor, lexer, parser, resource model, `.res` writer, and executable binder.
- `JWrc2Test/` — Microsoft Native Unit Tests for the library.

The milestone record in [`missing-pieces.md`](missing-pieces.md) contains the detailed implementation history, validation gates, and remaining work. Its latest recorded gate reports a successful Debug x64 full-solution build and 51 passing JWrc2Test tests.
