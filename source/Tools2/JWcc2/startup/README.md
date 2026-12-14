# JWcc2 MASM startup modules

These modules provide a small executable entry point for MASM output that defines a C-style `main(int argc, char **argv)`. They do not link or initialize the C runtime. Assemble only the file matching the target and object format.

The command examples below assume the current directory is `source/Tools2/JWcc2/startup`; otherwise use full paths to the `.asm` files. MASM resolves source paths relative to its current working directory.

| File | Target | Entry | Command-line source |
| --- | --- | --- | --- |
