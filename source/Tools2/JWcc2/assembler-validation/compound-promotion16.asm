OPTION CASEMAP:NONE
.386
OPTION SEGMENT:USE16
.MODEL SMALL
.STACK 100h
DGROUP GROUP JWCC2_DATA
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
JWCC2_DATA ENDS
.CODE
PUBLIC divide_compound
divide_compound PROC
push bp
mov bp, sp
sub sp, 18
mov WORD PTR [bp - 2], bx
mov ax, WORD PTR [bp + 4]
mov BYTE PTR [bp - 3], al
mov ax, WORD PTR [bp + 6]
mov WORD PTR [bp - 6], ax
lea ax, [bp - 3]
mov WORD PTR [bp - 8], ax
lea ax, [bp - 6]
mov WORD PTR [bp - 10], ax
mov ax, [bp - 10]
mov bx, ax
mov ax, WORD PTR [bx]
mov WORD PTR [bp - 12], ax
mov ax, [bp - 8]
mov bx, ax
mov al, BYTE PTR [bx]
mov BYTE PTR [bp - 14], al
mov ax, [bp - 12]
mov bx, ax
mov al, [bp - 14]
xor ah, ah
cwd
idiv bx
mov ax, ax
mov WORD PTR [bp - 16], ax
mov ax, [bp - 16]
mov BYTE PTR [bp - 18], al
mov ax, [bp - 8]
mov bx, ax
mov al, [bp - 18]
xor ah, ah
mov bx, bx
mov BYTE PTR [bx], al
mov al, [bp - 18]
xor ah, ah
jmp divide_compound_exit
divide_compound_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
divide_compound ENDP
PUBLIC modulo_compound
modulo_compound PROC
push bp
mov bp, sp
sub sp, 18
mov WORD PTR [bp - 2], bx
mov ax, WORD PTR [bp + 4]
mov BYTE PTR [bp - 3], al
mov ax, WORD PTR [bp + 6]
mov WORD PTR [bp - 6], ax
lea ax, [bp - 3]
mov WORD PTR [bp - 8], ax
lea ax, [bp - 6]
mov WORD PTR [bp - 10], ax
mov ax, [bp - 10]
mov bx, ax
mov ax, WORD PTR [bx]
mov WORD PTR [bp - 12], ax
mov ax, [bp - 8]
mov bx, ax
mov al, BYTE PTR [bx]
mov BYTE PTR [bp - 14], al
mov ax, [bp - 12]
mov bx, ax
mov al, [bp - 14]
xor ah, ah
cwd
idiv bx
mov ax, dx
mov WORD PTR [bp - 16], ax
mov ax, [bp - 16]
mov BYTE PTR [bp - 18], al
mov ax, [bp - 8]
mov bx, ax
mov al, [bp - 18]
xor ah, ah
mov bx, bx
mov BYTE PTR [bx], al
mov al, [bp - 18]
xor ah, ah
jmp modulo_compound_exit
modulo_compound_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
modulo_compound ENDP
PUBLIC signed_shift
signed_shift PROC
push bp
mov bp, sp
sub sp, 18
mov WORD PTR [bp - 2], bx
mov ax, WORD PTR [bp + 4]
mov BYTE PTR [bp - 3], al
mov ax, WORD PTR [bp + 6]
mov WORD PTR [bp - 6], ax
lea ax, [bp - 3]
mov WORD PTR [bp - 8], ax
lea ax, [bp - 6]
mov WORD PTR [bp - 10], ax
mov ax, [bp - 10]
mov bx, ax
mov ax, WORD PTR [bx]
mov WORD PTR [bp - 12], ax
mov ax, [bp - 8]
mov bx, ax
mov al, BYTE PTR [bx]
mov BYTE PTR [bp - 14], al
mov ax, [bp - 12]
mov bx, ax
mov al, [bp - 14]
cbw
mov cx, bx
sar ax, cl
mov WORD PTR [bp - 16], ax
mov ax, [bp - 16]
mov BYTE PTR [bp - 18], al
mov ax, [bp - 8]
mov bx, ax
mov al, [bp - 18]
cbw
mov bx, bx
mov BYTE PTR [bx], al
mov al, [bp - 18]
cbw
jmp signed_shift_exit
signed_shift_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
signed_shift ENDP
PUBLIC unsigned_shift
unsigned_shift PROC
push bp
mov bp, sp
sub sp, 16
mov WORD PTR [bp - 2], bx
mov ax, WORD PTR [bp + 4]
mov WORD PTR [bp - 4], ax
mov ax, WORD PTR [bp + 6]
mov WORD PTR [bp - 6], ax
lea ax, [bp - 4]
mov WORD PTR [bp - 8], ax
lea ax, [bp - 6]
mov WORD PTR [bp - 10], ax
mov ax, [bp - 10]
mov bx, ax
mov ax, WORD PTR [bx]
mov WORD PTR [bp - 12], ax
mov ax, [bp - 8]
mov bx, ax
mov ax, WORD PTR [bx]
mov WORD PTR [bp - 14], ax
mov ax, [bp - 12]
mov bx, ax
mov ax, [bp - 14]
mov cx, bx
shr ax, cl
mov WORD PTR [bp - 16], ax
mov ax, [bp - 8]
mov bx, ax
mov ax, [bp - 16]
mov bx, bx
mov WORD PTR [bx], ax
mov ax, [bp - 16]
jmp unsigned_shift_exit
unsigned_shift_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
unsigned_shift ENDP
END
