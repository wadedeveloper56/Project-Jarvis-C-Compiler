OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
single_fp_0 REAL4 1.5
exponent_fp_0 REAL8 1.0E2
.CODE
PUBLIC single
single PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 48
.allocstack 48
.endprolog
movss xmm0, DWORD PTR single_fp_0
movss DWORD PTR [rbp - 8], xmm0
movss xmm0, DWORD PTR [rbp - 8]
jmp single_exit
single_exit:
mov rsp, rbp
pop rbp
ret
single ENDP
PUBLIC exponent
exponent PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 48
.allocstack 48
.endprolog
movsd xmm0, QWORD PTR exponent_fp_0
movsd QWORD PTR [rbp - 8], xmm0
movsd xmm0, QWORD PTR [rbp - 8]
jmp exponent_exit
exponent_exit:
mov rsp, rbp
pop rbp
ret
exponent ENDP
PUBLIC arithmetic
arithmetic PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 96
.allocstack 96
.endprolog
movsd QWORD PTR [rbp - 8], xmm0
movsd QWORD PTR [rbp - 16], xmm1
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 24], rax
mov r10, [rbp - 24]
movsd xmm0, QWORD PTR [r10]
movsd QWORD PTR [rbp - 32], xmm0
lea rax, [rbp - 16]
mov QWORD PTR [rbp - 40], rax
mov r10, [rbp - 40]
movsd xmm0, QWORD PTR [r10]
movsd QWORD PTR [rbp - 48], xmm0
movsd xmm0, QWORD PTR [rbp - 32]
addsd xmm0, QWORD PTR [rbp - 48]
movsd QWORD PTR [rbp - 56], xmm0
movsd xmm0, QWORD PTR [rbp - 56]
jmp arithmetic_exit
arithmetic_exit:
mov rsp, rbp
pop rbp
ret
arithmetic ENDP
PUBLIC integer
integer PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 48
.allocstack 48
.endprolog
mov rax, 42
mov DWORD PTR [rbp - 8], eax
movsxd rax, DWORD PTR [rbp - 8]
jmp integer_exit
integer_exit:
mov rsp, rbp
pop rbp
ret
integer ENDP
END
