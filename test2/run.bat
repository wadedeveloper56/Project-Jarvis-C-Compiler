@ECHO ON

SET CD=%CD%
MKDIR %CD%\bin
MKDIR %CD%\bin\windows
MKDIR %CD%\bin\windows\16bit
MKDIR %CD%\bin\windows\32bit
MKDIR %CD%\bin\windows\64bit
SET DIRECTORY=C:\projects\OSDev\Project-Jarvis-C-Compiler\bin\tools\Release\x64

REM %DIRECTORY%\JWcc2 -m16 -o test16.asm test1.c > test16.c.log
REM %DIRECTORY%\JWasm2 -16 -f obj -map test16.map -o test16.obj test16.asm > test16.asm.log

REM %DIRECTORY%\JWcc2 -m32 -o test32.asm test1.c > test32.c.log
REM %DIRECTORY%\JWasm2 -32 -f obj -map test32.map -o test32.obj test32.asm > test32.asm.log

REM %DIRECTORY%\JWcc2 -m64 -o test64.asm test1.c > test64.c.log
REM %DIRECTORY%\JWasm2 -64 -f obj -map test64.map -o test64.obj test64.asm > test64.asm.log

%DIRECTORY%\pedump C:\projects\OSDev\Project-Jarvis-C-Compiler\bin\tools\Release\x64\JarvisIDE.exe > jarviside.txt
