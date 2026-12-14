```
Inspect the root .sln and an existing .vcxproj in this repository to match our Platform Toolset, Windows SDK version, and folder conventions. Create an implementation plan across three projects (dump/, dumplib/, dumptest/) using C++20 (/std:c++20, /W4) and zero external dependencies:
• dump: Console .exe containing only main.cpp, linking dumplib.
• dumplib: Static .lib containing all parsing and hex-dump functionality, writing all output to a caller-supplied std::ostream&.
• dumptest: Microsoft Native Unit Test project (CppUnitTest.h) linking dumplib.

Organize the plan into 5 milestones:
1. Solution Scaffolding & Core Utilities: Configure dumplib.vcxproj, dump.vcxproj, and dumptest.vcxproj in the .sln. Implement safe file loading, canonical 16-byte HexDump(std::span<const std::byte>, size_t, std::ostream&), dump/main.cpp, and initial dumptest unit tests for HexDump.
2. Format Router: Magic-byte detector (MZ, !<arch>\n, COFF machine types, OMF 0x80 THEADR / 0xF0 library header) in dumplib with unit tests in dumptest.
3. COFF & PE32/PE32+ Parser: DOS, COFF, Optional (32/64-bit), and Section headers, Symbol/String tables, Import/Export directories, plus HexDump of section data and overlays, with synthetic byte-buffer unit tests in dumptest.
4. COFF Archive (.lib) Parser: 60-byte member headers, 1st/2nd linker members, // longnames table, routing embedded .obj spans to the COFF parser, plus unit tests in dumptest.
5. OMF 16/32-bit Parser: Variable-length record loop (THEADR, LNAMES, SEGDEF, PUBDEF, EXTDEF, LEDATA, LIDATA, FIXUPP, MODEND), HexDump of data payloads and unknown records, plus unit tests in dumptest.

List the exact file tree under dump/, dumplib/, and dumptest/ and define the core C++20 structs and DiagCode catalog.
```
