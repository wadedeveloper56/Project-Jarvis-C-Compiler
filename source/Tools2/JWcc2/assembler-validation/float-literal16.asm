OPTION CASEMAP:NONE
.386
OPTION SEGMENT:USE16
.MODEL SMALL
.STACK 100h
DGROUP GROUP JWCC2_DATA
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
single_fp_0 REAL4 1.5
exponent_fp_0 REAL8 1.0E2
JWCC2_DATA ENDS
.CODE
PUBLIC single
single PROC
push bp
mov bp, sp
sub sp, 6
mov WORD PTR [bp - 2], bx
fld DWORD PTR single_fp_0
fstp DWORD PTR [bp - 6]
fld DWORD PTR [bp - 6]
jmp single_exit
single_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
single ENDP
PUBLIC exponent
exponent PROC
push bp
mov bp, sp
sub sp, 10
mov WORD PTR [bp - 2], bx
fld QWORD PTR exponent_fp_0
fstp QWORD PTR [bp - 10]
fld QWORD PTR [bp - 10]
jmp exponent_exit
exponent_exit:
mov sp, bp
pop bp
ret
exponent ENDP
PUBLIC arithmetic
arithmetic PROC
push bp
mov bp, sp
sub sp, 46
mov WORD PTR [bp - 2], bx
mov ax, WORD PTR [bp + 4]
mov WORD PTR [bp - 10 + 0], ax
mov ax, WORD PTR [bp + 6]
mov WORD PTR [bp - 10 + 2], ax
mov ax, WORD PTR [bp + 8]
mov WORD PTR [bp - 10 + 4], ax
mov ax, WORD PTR [bp + 10]
mov WORD PTR [bp - 10 + 6], ax
mov ax, WORD PTR [bp + 12]
mov WORD PTR [bp - 18 + 0], ax
mov ax, WORD PTR [bp + 14]
mov WORD PTR [bp - 18 + 2], ax
mov ax, WORD PTR [bp + 16]
mov WORD PTR [bp - 18 + 4], ax
mov ax, WORD PTR [bp + 18]
mov WORD PTR [bp - 18 + 6], ax
lea ax, [bp - 10]
mov WORD PTR [bp - 20], ax
mov bx, [bp - 20]
fld QWORD PTR [bx]
fstp QWORD PTR [bp - 28]
lea ax, [bp - 18]
mov WORD PTR [bp - 30], ax
mov bx, [bp - 30]
fld QWORD PTR [bx]
fstp QWORD PTR [bp - 38]
fld QWORD PTR [bp - 38]
fld QWORD PTR [bp - 28]
faddp st(1), st(0)
fstp QWORD PTR [bp - 46]
fld QWORD PTR [bp - 46]
jmp arithmetic_exit
arithmetic_exit:
mov sp, bp
pop bp
ret
arithmetic ENDP
PUBLIC integer
integer PROC
push bp
mov bp, sp
sub sp, 4
mov WORD PTR [bp - 2], bx
mov ax, 42
mov WORD PTR [bp - 4], ax
mov ax, [bp - 4]
jmp integer_exit
integer_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
integer ENDP
END
