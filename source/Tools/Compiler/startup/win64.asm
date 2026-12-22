OPTION CASEMAP:NONE

includelib kernel32.lib

.DATA?
win64Argc       DWORD ?
win64Argv       QWORD 16385 DUP (?)
win64ArgStorage BYTE 32768 DUP (?)
win64QuoteState BYTE ?

.CODE
EXTERN GetCommandLineA:PROC
EXTERN ExitProcess:PROC
EXTERN main:PROC
PUBLIC JWcc2Win64Startup

JWcc2Win64Startup PROC FRAME
	sub rsp, 28h
	.allocstack 28h
	.endprolog
	call GetCommandLineA
	mov rsi, rax
	lea rdi, win64ArgStorage
	mov QWORD PTR win64Argv, rdi
	xor ebx, ebx
	mov BYTE PTR win64QuoteState, 0

win64ParseArgv0:
	mov al, [rsi]
	test al, al
	jz win64EndArgv0
	cmp al, 22h
	je win64ToggleArgv0Quote
	cmp al, 20h
	je win64Argv0Whitespace
	cmp al, 9
	je win64Argv0Whitespace
	mov [rdi], al
	inc rdi
	inc rsi
	jmp win64ParseArgv0

win64ToggleArgv0Quote:
	xor BYTE PTR win64QuoteState, 1
	inc rsi
	jmp win64ParseArgv0

win64Argv0Whitespace:
	cmp BYTE PTR win64QuoteState, 0
	jne win64CopyArgv0Whitespace
	jmp win64EndArgv0

win64CopyArgv0Whitespace:
	mov [rdi], al
	inc rdi
	inc rsi
	jmp win64ParseArgv0

win64EndArgv0:
	mov BYTE PTR [rdi], 0
	inc rdi
	mov DWORD PTR win64Argc, 1

win64SkipWhitespace:
	mov al, [rsi]
	cmp al, 20h
	je win64SkipWhitespaceByte
	cmp al, 9
	jne win64StartNextArgument
win64SkipWhitespaceByte:
	inc rsi
	jmp win64SkipWhitespace

win64StartNextArgument:
	test al, al
	jz win64ArgumentsDone
	mov eax, win64Argc
	lea rcx, win64Argv
	mov QWORD PTR [rcx+rax*8], rdi
	inc win64Argc
	mov BYTE PTR win64QuoteState, 0

win64ParseArgument:
	xor ecx, ecx
win64CountBackslashes:
	cmp BYTE PTR [rsi], 5Ch
	jne win64BackslashesCounted
	inc ecx
	inc rsi
	jmp win64CountBackslashes

win64BackslashesCounted:
	cmp BYTE PTR [rsi], 22h
	je win64BackslashesBeforeQuote
	mov edx, ecx
	jmp win64WriteBackslashes

win64BackslashesBeforeQuote:
	mov edx, ecx
	shr edx, 1
win64WriteBackslashes:
	test edx, edx
	jz win64BackslashesWritten
	mov BYTE PTR [rdi], 5Ch
	inc rdi
	dec edx
	jmp win64WriteBackslashes

win64BackslashesWritten:
	cmp BYTE PTR [rsi], 22h
	jne win64ProcessArgumentByte
	inc rsi
	test cl, 1
	jnz win64WriteLiteralQuote
	cmp BYTE PTR win64QuoteState, 0
	je win64ToggleArgumentQuote
	cmp BYTE PTR [rsi], 22h
	jne win64ToggleArgumentQuote
	mov BYTE PTR [rdi], 22h
	inc rdi
	inc rsi
	jmp win64ParseArgument

win64ToggleArgumentQuote:
	xor BYTE PTR win64QuoteState, 1
	jmp win64ParseArgument

win64WriteLiteralQuote:
	mov BYTE PTR [rdi], 22h
	inc rdi
	jmp win64ParseArgument

win64ProcessArgumentByte:
	mov al, [rsi]
	test al, al
	jz win64EndArgument
	cmp al, 20h
	je win64ArgumentWhitespace
	cmp al, 9
	je win64ArgumentWhitespace
	mov [rdi], al
	inc rdi
	inc rsi
	jmp win64ParseArgument

win64ArgumentWhitespace:
	cmp BYTE PTR win64QuoteState, 0
	jne win64CopyArgumentWhitespace
	inc rsi
	jmp win64EndArgument

win64CopyArgumentWhitespace:
	mov [rdi], al
	inc rdi
	inc rsi
	jmp win64ParseArgument

win64EndArgument:
	mov BYTE PTR [rdi], 0
	inc rdi
	jmp win64SkipWhitespace

win64ArgumentsDone:
	mov eax, win64Argc
	lea rcx, win64Argv
	mov QWORD PTR [rcx+rax*8], 0
	mov ecx, win64Argc
	lea rdx, win64Argv
	call main
	mov ecx, eax
	call ExitProcess
JWcc2Win64Startup ENDP

END JWcc2Win64Startup