# JWcc2 MASM startup modules

These modules provide a small executable entry point for MASM output that defines a C-style `main(int argc, char **argv)`. They do not link or initialize the C runtime. Assemble only the file matching the target and object format.

The command examples below assume the current directory is `source/Tools2/JWcc2/startup`; otherwise use full paths to the `.asm` files. MASM resolves source paths relative to its current working directory.

| File | Target | Entry | Command-line source |
| --- | --- | --- | --- |
| `dos16.asm` | 16-bit real-mode DOS, OMF/MZ | `Dos16Startup` (the MASM `END` entry) | DOS PSP command tail |

## 16-bit DOS

Assemble with a MASM version that supports 16-bit OMF output (`/omf`) and link with a DOS MZ linker. `dos16.asm` declares the DOS module entry through `END Dos16Startup`; include this object with the JWcc2 `-m16` object. The startup obtains `argv[0]` from the DOS environment block and parses the PSP tail. Quotes group whitespace and are removed; backslashes are ordinary characters. The PSP tail is limited to 127 bytes. The startup supports up to 64 command-line arguments in addition to `argv[0]`.

