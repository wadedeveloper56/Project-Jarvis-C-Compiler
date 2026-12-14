.386
OPTION SEGMENT:USE16
OPTION CASEMAP:NONE
.MODEL SMALL
.STACK 100h

.DATA
dosPsp          DW ?
dosArgc         DW ?
dosArgv         DW 66 DUP (?)
dosArgStorage   DB 512 DUP (0)
dosArgEnd       DW ?
dosTailLength   DW ?
dosQuoteState   DB ?

.CODE
EXTERN main:NEAR
PUBLIC Dos16Startup

Dos16Startup PROC NEAR
	mov bp, ds
	mov ax, @data
	mov ds, ax
	mov dosPsp, bp

	mov WORD PTR dosArgv, OFFSET dosArgStorage
	mov dosArgc, 1
	mov di, OFFSET dosArgStorage

	mov ax, dosPsp
	mov es, ax
	mov ax, es:[2Ch]
	or ax, ax
	jz dosNoProgramPath

	mov es, ax
	xor si, si
dosFindEnvironmentEnd:
	cmp BYTE PTR es:[si], 0
	jne dosNextEnvironmentByte
	inc si
	cmp BYTE PTR es:[si], 0
	je dosFoundEnvironmentEnd
dosNextEnvironmentByte:
	inc si
	jmp dosFindEnvironmentEnd
dosFoundEnvironmentEnd:
	add si, 3
dosCopyProgramPath:
	mov al, es:[si]
	inc si
	mov [di], al
	inc di
	or al, al
	jnz dosCopyProgramPath
	jmp dosProgramPathReady

dosNoProgramPath:
	xor al, al
	mov [di], al
	inc di
dosProgramPathReady:
	mov dosArgEnd, di

	mov ax, dosPsp
	mov es, ax
	mov si, 81h
	movzx cx, BYTE PTR es:[80h]
	mov dosTailLength, cx
	mov bx, dosArgc

dosSkipSeparators:
	cmp dosTailLength, 0
	je dosArgumentsDone
	mov al, es:[si]
	cmp al, 0Dh
	je dosArgumentsDone
	cmp al, ' '
	je dosSkipOneSeparator
	cmp al, 9
	jne dosBeginArgument
dosSkipOneSeparator:
	inc si
	dec dosTailLength
	jmp dosSkipSeparators

dosBeginArgument:
	cmp bx, 65
	jae dosArgumentsDone
	mov ax, bx
	shl ax, 1
	mov di, OFFSET dosArgv
	add di, ax
	mov ax, dosArgEnd
	mov [di], ax
	mov di, dosArgEnd
	mov BYTE PTR dosQuoteState, 0

dosCopyArgument:
	cmp dosTailLength, 0
	je dosEndArgument
	mov al, es:[si]
	cmp al, 0Dh
	je dosEndArgument
	cmp al, ' '
	je dosArgumentSeparator
	cmp al, 9
	je dosArgumentSeparator
	inc si
	dec dosTailLength
	cmp al, '"'
	jne dosCopyArgumentByte
	xor BYTE PTR dosQuoteState, 1
	jmp dosCopyArgument

dosArgumentSeparator:
	cmp dosQuoteState, 0
	jne dosQuotedSeparator
	inc si
	dec dosTailLength
	jmp dosEndArgument

dosQuotedSeparator:
	inc si
	dec dosTailLength
	jmp dosCopyArgumentByte

dosCopyArgumentByte:
	mov [di], al
	inc di
	jmp dosCopyArgument

dosEndArgument:
	xor al, al
	mov [di], al
	inc di
	mov dosArgEnd, di
	inc bx
	mov dosArgc, bx
	jmp dosSkipSeparators

dosArgumentsDone:
	mov ax, dosArgc
	shl ax, 1
	mov di, OFFSET dosArgv
	add di, ax
	mov WORD PTR [di], 0
	mov ax, @data
	mov es, ax
	mov ax, OFFSET dosArgv
	push ax
	push dosArgc
	call main
	add sp, 4
	mov ah, 4Ch
	int 21h
Dos16Startup ENDP

END Dos16Startup