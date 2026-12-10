OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
.CODE
PUBLIC sum5
sum5 PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 176
.allocstack 176
.endprolog
mov rax, rcx
mov DWORD PTR [rbp - 4], eax
mov rax, rdx
mov DWORD PTR [rbp - 8], eax
mov rax, r8
mov DWORD PTR [rbp - 12], eax
mov rax, r9
mov DWORD PTR [rbp - 16], eax
mov rax, QWORD PTR [rbp + 48]
mov DWORD PTR [rbp - 20], eax
lea rax, [rbp - 4]
mov QWORD PTR [rbp - 32], rax
mov rax, [rbp - 32]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 40], eax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 48], rax
mov rax, [rbp - 48]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 56], eax
movsxd rax, DWORD PTR [rbp - 56]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 40]
add rax, r8
mov DWORD PTR [rbp - 64], eax
lea rax, [rbp - 12]
mov QWORD PTR [rbp - 72], rax
mov rax, [rbp - 72]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 80], eax
movsxd rax, DWORD PTR [rbp - 80]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 64]
add rax, r8
mov DWORD PTR [rbp - 88], eax
lea rax, [rbp - 16]
mov QWORD PTR [rbp - 96], rax
mov rax, [rbp - 96]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 104], eax
movsxd rax, DWORD PTR [rbp - 104]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 88]
add rax, r8
mov DWORD PTR [rbp - 112], eax
lea rax, [rbp - 20]
mov QWORD PTR [rbp - 120], rax
mov rax, [rbp - 120]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 128], eax
movsxd rax, DWORD PTR [rbp - 128]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 112]
add rax, r8
mov DWORD PTR [rbp - 136], eax
movsxd rax, DWORD PTR [rbp - 136]
jmp sum5_exit
sum5_exit:
mov rsp, rbp
pop rbp
ret
sum5 ENDP
PUBLIC main
main PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 144
.allocstack 144
.endprolog
lea rax, sum5
mov QWORD PTR [rbp - 8], rax
mov rax, 10
mov DWORD PTR [rbp - 16], eax
mov rax, 20
mov DWORD PTR [rbp - 24], eax
mov rax, 30
mov DWORD PTR [rbp - 32], eax
mov rax, 40
mov DWORD PTR [rbp - 40], eax
mov rax, 50
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov QWORD PTR [rsp + 32], rax
movsxd rax, DWORD PTR [rbp - 16]
mov rcx, rax
movsxd rax, DWORD PTR [rbp - 24]
mov rdx, rax
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 40]
mov r9, rax
mov rax, [rbp - 8]
call rax
mov DWORD PTR [rbp - 56], eax
mov rax, 150
mov DWORD PTR [rbp - 64], eax
movsxd rax, DWORD PTR [rbp - 64]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 56]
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
mov rax, 7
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
