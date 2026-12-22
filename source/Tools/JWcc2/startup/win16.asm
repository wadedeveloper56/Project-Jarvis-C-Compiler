.386
OPTION SEGMENT:USE16
OPTION CASEMAP:NONE
.MODEL SMALL

.DATA
win16Argc        DW ?
win16Argv        DW 66 DUP (?)
win16ArgStorage  DB 256 DUP (0)
win16QuoteState  DB ?

.CODE
EXTERN main:NEAR
EXTERN GetModuleFileName:FAR
PUBLIC WinMain

WinMain PROC FAR PASCAL
	push bp
	mov bp, sp
	push ds
	mov ax, @data
	mov ds, ax

	mov WORD PTR win16Argv, OFFSET win16ArgStorage
	mov win16Argc, 1

	push WORD PTR [bp+6]
	push ds
	push OFFSET win16ArgStorage
	push 128
	call FAR PTR GetModuleFileName
	mov BYTE PTR win16ArgStorage+127, 0

	mov ax, [bp+12]
	mov es, ax
	mov si, [bp+10]
	mov di, OFFSET win16ArgStorage+128
	mov bx, 1

win16SkipSeparators:
	mov al, es:[si]
	or al, al
	jz win16ArgumentsDone
	cmp al, ' '
	je win16SkipOneSeparator
	cmp al, 9
	jne win16BeginArgument
win16SkipOneSeparator:
	inc si
	jmp win16SkipSeparators

win16BeginArgument:
	cmp bx, 65
	jae win16ArgumentsDone
	push di
	mov ax, bx
	shl ax, 1
	mov di, OFFSET win16Argv
	add di, ax
	pop ax
	mov [di], ax
	mov di, ax
	mov BYTE PTR win16QuoteState, 0

win16CopyArgument:
	mov al, es:[si]
	or al, al
	jz win16EndArgument
	cmp al, ' '
	je win16ArgumentSeparator
	cmp al, 9
	je win16ArgumentSeparator
	inc si
	cmp al, '"'
	jne win16CopyArgumentByte
	xor BYTE PTR win16QuoteState, 1
	jmp win16CopyArgument

win16ArgumentSeparator:
	cmp win16QuoteState, 0
	jne win16QuotedSeparator
	inc si
	jmp win16EndArgument

win16QuotedSeparator:
	inc si
	jmp win16CopyArgumentByte

win16CopyArgumentByte:
	mov [di], al
	inc di
	jmp win16CopyArgument

win16EndArgument:
	xor al, al
	mov [di], al
	inc di
	inc bx
	mov win16Argc, bx
	jmp win16SkipSeparators

win16ArgumentsDone:
	mov ax, win16Argc
	shl ax, 1
	mov di, OFFSET win16Argv
	add di, ax
	mov WORD PTR [di], 0
	mov ax, @data
	mov es, ax
	mov ax, OFFSET win16Argv
	push ax
	push win16Argc
	call main
	add sp, 4
	pop ds
	pop bp
	retf 10
WinMain ENDP

END WinMain