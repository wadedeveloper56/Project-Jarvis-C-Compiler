OPTION CASEMAP:NONE
.386
.MODEL FLAT, C
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
single_fp_0 REAL4 1.5
exponent_fp_0 REAL8 1.0E2
JWCC2_DATA ENDS
.CODE
PUBLIC single
single PROC
push ebp
mov ebp, esp
sub esp, 4
fld DWORD PTR single_fp_0
fstp DWORD PTR [ebp - 4]
fld DWORD PTR [ebp - 4]
jmp single_exit
single_exit:
mov esp, ebp
pop ebp
ret
single ENDP
PUBLIC exponent
exponent PROC
push ebp
mov ebp, esp
sub esp, 8
fld QWORD PTR exponent_fp_0
fstp QWORD PTR [ebp - 8]
fld QWORD PTR [ebp - 8]
jmp exponent_exit
exponent_exit:
mov esp, ebp
pop ebp
ret
exponent ENDP
PUBLIC arithmetic
arithmetic PROC
push ebp
mov ebp, esp
sub esp, 48
mov eax, DWORD PTR [ebp + 8]
mov DWORD PTR [ebp - 8 + 0], eax
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8 + 4], eax
mov eax, DWORD PTR [ebp + 16]
mov DWORD PTR [ebp - 16 + 0], eax
mov eax, DWORD PTR [ebp + 20]
mov DWORD PTR [ebp - 16 + 4], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 20], eax
mov edx, [ebp - 20]
fld QWORD PTR [edx]
fstp QWORD PTR [ebp - 28]
lea eax, [ebp - 16]
mov DWORD PTR [ebp - 32], eax
mov edx, [ebp - 32]
fld QWORD PTR [edx]
fstp QWORD PTR [ebp - 40]
fld QWORD PTR [ebp - 40]
fld QWORD PTR [ebp - 28]
faddp st(1), st(0)
fstp QWORD PTR [ebp - 48]
fld QWORD PTR [ebp - 48]
jmp arithmetic_exit
arithmetic_exit:
mov esp, ebp
pop ebp
ret
arithmetic ENDP
PUBLIC integer
integer PROC
push ebp
mov ebp, esp
sub esp, 4
mov eax, 42
mov DWORD PTR [ebp - 4], eax
mov eax, [ebp - 4]
jmp integer_exit
integer_exit:
mov esp, ebp
pop ebp
ret
integer ENDP
END
