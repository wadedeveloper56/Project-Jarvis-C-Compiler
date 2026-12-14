In Agent Mode, Copilot can compile all three projects with msbuild and execute dumptest.dll directly via vstest.console.exe after every milestone.

Prompt 1 (Scaffold, Build & First Test Run):

```
Execute Milestones 1 and 2 across dumplib, dump, and dumptest. Build all three projects with msbuild /p:Configuration=Debug /p:Platform=x64, run vstest.console.exe on dumptest.dll in the terminal, and verify all tests pass with zero /W4 warnings."
```

Prompt 2 (COFF/PE Parser & Unit Tests):

```
Execute Milestone 3 in dumplib and add comprehensive unit tests in dumptest covering COFF .obj, PE32, PE32+, and truncated-buffer safety. Build with msbuild, run vstest.console.exe, and test dump.exe on one of our solution's compiled binaries."
```
Prompt 3 (Archives & OMF Parser & Unit Tests):

```
Execute Milestones 4 and 5 in dumplib and add unit tests in dumptest for COFF .lib archives and 16/32-bit OMF records. Build the solution and run vstest.console.exe to confirm 100% of unit tests pass."
```
