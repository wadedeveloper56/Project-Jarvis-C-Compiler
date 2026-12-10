OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
main_fp_2 REAL8 2.0
main_fp_4 REAL8 4.0
main_fp_5 REAL8 5.0
main_fp_7 REAL8 11.0
.CODE
PUBLIC mixed_sum
mixed_sum PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 144
.allocstack 144
.endprolog
mov rax, rcx
mov DWORD PTR [rbp - 4], eax
movsd QWORD PTR [rbp - 16], xmm1
mov rax, r8
mov DWORD PTR [rbp - 20], eax
movsd QWORD PTR [rbp - 32], xmm3
mov rax, QWORD PTR [rbp + 48]
mov QWORD PTR [rbp - 40 + 0], rax
lea rax, [rbp - 16]
mov QWORD PTR [rbp - 48], rax
mov r10, [rbp - 48]
movsd xmm0, QWORD PTR [r10]
movsd QWORD PTR [rbp - 56], xmm0
lea rax, [rbp - 32]
mov QWORD PTR [rbp - 64], rax
mov r10, [rbp - 64]
movsd xmm0, QWORD PTR [r10]
movsd QWORD PTR [rbp - 72], xmm0
movsd xmm0, QWORD PTR [rbp - 56]
addsd xmm0, QWORD PTR [rbp - 72]
movsd QWORD PTR [rbp - 80], xmm0
lea rax, [rbp - 40]
mov QWORD PTR [rbp - 88], rax
mov r10, [rbp - 88]
movsd xmm0, QWORD PTR [r10]
movsd QWORD PTR [rbp - 96], xmm0
movsd xmm0, QWORD PTR [rbp - 80]
addsd xmm0, QWORD PTR [rbp - 96]
movsd QWORD PTR [rbp - 104], xmm0
movsd xmm0, QWORD PTR [rbp - 104]
jmp mixed_sum_exit
mixed_sum_exit:
mov rsp, rbp
pop rbp
ret
mixed_sum ENDP
PUBLIC main
main PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 144
.allocstack 144
.endprolog
lea rax, mixed_sum
mov QWORD PTR [rbp - 8], rax
mov rax, 1
mov DWORD PTR [rbp - 16], eax
movsd xmm0, QWORD PTR main_fp_2
movsd QWORD PTR [rbp - 24], xmm0
mov rax, 3
mov DWORD PTR [rbp - 32], eax
movsd xmm0, QWORD PTR main_fp_4
movsd QWORD PTR [rbp - 40], xmm0
movsd xmm0, QWORD PTR main_fp_5
movsd QWORD PTR [rbp - 48], xmm0
movsd xmm4, QWORD PTR [rbp - 48]
movsd QWORD PTR [rsp + 32], xmm4
movsxd rax, DWORD PTR [rbp - 16]
mov rcx, rax
movsd xmm1, QWORD PTR [rbp - 24]
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movsd xmm3, QWORD PTR [rbp - 40]
mov rax, [rbp - 8]
call rax
movsd QWORD PTR [rbp - 56], xmm0
movsd xmm0, QWORD PTR main_fp_7
movsd QWORD PTR [rbp - 64], xmm0
mov rax, [rbp - 64]
mov r8, rax
mov rax, [rbp - 56]
cmp rax, r8
sete al
movzx rax, al
mov DWORD PTR [rbp - 72], eax
movsxd rax, DWORD PTR [rbp - 72]
cmp rax, 0
jne main_L0
jmp main_L1
main_L0:
mov rax, 0
mov DWORD PTR [rbp - 80], eax
movsxd rax, DWORD PTR [rbp - 80]
mov DWORD PTR [rbp - 88], eax
jmp main_L2
main_L1:
mov rax, 9
mov DWORD PTR [rbp - 96], eax
movsxd rax, DWORD PTR [rbp - 96]
mov DWORD PTR [rbp - 88], eax
main_L2:
movsxd rax, DWORD PTR [rbp - 88]
jmp main_exit
main_exit:
mov rsp, rbp
pop rbp
ret
main ENDP
END
