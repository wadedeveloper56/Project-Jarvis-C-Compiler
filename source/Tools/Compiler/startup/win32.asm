.386
.MODEL FLAT, C
OPTION CASEMAP:NONE

includelib kernel32.lib

.DATA?
win32Argc       DWORD ?
win32Argv       DWORD 16385 DUP (?)
win32ArgStorage BYTE 32768 DUP (?)
win32QuoteState BYTE ?

.CODE
GetCommandLineA PROTO STDCALL
ExitProcess PROTO STDCALL, dwExitCode:DWORD
EXTERN main:PROC
PUBLIC JWcc2Win32Startup

JWcc2Win32Startup PROC
	invoke GetCommandLineA
	mov esi, eax
	mov edi, OFFSET win32ArgStorage
	mov DWORD PTR win32Argv, edi
	xor ebx, ebx
	mov BYTE PTR win32QuoteState, 0

win32ParseArgv0:
	mov al, [esi]
	test al, al
	jz win32EndArgv0
	cmp al, 22h
	je win32ToggleArgv0Quote
	cmp al, 20h
	je win32Argv0Whitespace
	cmp al, 9
	je win32Argv0Whitespace
	mov [edi], al
	inc edi
	inc esi
	jmp win32ParseArgv0

win32ToggleArgv0Quote:
	xor BYTE PTR win32QuoteState, 1
	inc esi
	jmp win32ParseArgv0

win32Argv0Whitespace:
	cmp BYTE PTR win32QuoteState, 0
	jne win32CopyArgv0Whitespace
	jmp win32EndArgv0

win32CopyArgv0Whitespace:
	mov [edi], al
	inc edi
	inc esi
	jmp win32ParseArgv0

win32EndArgv0:
	mov BYTE PTR [edi], 0
	inc edi
	mov DWORD PTR win32Argc, 1

win32SkipWhitespace:
	mov al, [esi]
	cmp al, 20h
	je win32SkipWhitespaceByte
	cmp al, 9
	jne win32StartNextArgument
win32SkipWhitespaceByte:
	inc esi
	jmp win32SkipWhitespace

win32StartNextArgument:
	test al, al
	jz win32ArgumentsDone
	mov eax, win32Argc
	mov DWORD PTR win32Argv[eax*4], edi
	inc win32Argc
	mov BYTE PTR win32QuoteState, 0

win32ParseArgument:
	xor ecx, ecx
win32CountBackslashes:
	cmp BYTE PTR [esi], 5Ch
	jne win32BackslashesCounted
	inc ecx
	inc esi
	jmp win32CountBackslashes

win32BackslashesCounted:
	cmp BYTE PTR [esi], 22h
	je win32BackslashesBeforeQuote
	mov edx, ecx
	jmp win32WriteBackslashes

win32BackslashesBeforeQuote:
	mov edx, ecx
	shr edx, 1
win32WriteBackslashes:
	test edx, edx
	jz win32BackslashesWritten
	mov BYTE PTR [edi], 5Ch
	inc edi
	dec edx
	jmp win32WriteBackslashes

win32BackslashesWritten:
	cmp BYTE PTR [esi], 22h
	jne win32ProcessArgumentByte
	inc esi
	test cl, 1
	jnz win32WriteLiteralQuote
	cmp BYTE PTR win32QuoteState, 0
	je win32ToggleArgumentQuote
	cmp BYTE PTR [esi], 22h
	jne win32ToggleArgumentQuote
	mov BYTE PTR [edi], 22h
	inc edi
	inc esi
	jmp win32ParseArgument

win32ToggleArgumentQuote:
	xor BYTE PTR win32QuoteState, 1
	jmp win32ParseArgument

win32WriteLiteralQuote:
	mov BYTE PTR [edi], 22h
	inc edi
	jmp win32ParseArgument

win32ProcessArgumentByte:
	mov al, [esi]
	test al, al
	jz win32EndArgument
	cmp al, 20h
	je win32ArgumentWhitespace
	cmp al, 9
	je win32ArgumentWhitespace
	mov [edi], al
	inc edi
	inc esi
	jmp win32ParseArgument

win32ArgumentWhitespace:
	cmp BYTE PTR win32QuoteState, 0
	jne win32CopyArgumentWhitespace
	inc esi
	jmp win32EndArgument

win32CopyArgumentWhitespace:
	mov [edi], al
	inc edi
	inc esi
	jmp win32ParseArgument

win32EndArgument:
	mov BYTE PTR [edi], 0
	inc edi
	jmp win32SkipWhitespace

win32ArgumentsDone:
	mov eax, win32Argc
	mov DWORD PTR win32Argv[eax*4], 0
	push OFFSET win32Argv
	push win32Argc
	call main
	add esp, 8
	invoke ExitProcess, eax
JWcc2Win32Startup ENDP

END JWcc2Win32Startup