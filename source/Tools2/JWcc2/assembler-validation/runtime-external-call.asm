OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
EXTERN external_bias:PROC
.CODE
PUBLIC main
main PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 96
.allocstack 96
.endprolog
lea rax, external_bias
mov QWORD PTR [rbp - 8], rax
mov rax, 37
mov DWORD PTR [rbp - 16], eax
movsxd rax, DWORD PTR [rbp - 16]
mov rcx, rax
mov rax, [rbp - 8]
call rax
mov DWORD PTR [rbp - 24], eax
mov rax, 42
mov DWORD PTR [rbp - 32], eax
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 24]
cmp rax, r8
sete al
movzx rax, al
mov DWORD PTR [rbp - 40], eax
movsxd rax, DWORD PTR [rbp - 40]
cmp rax, 0
jne main_L0
jmp main_L1
main_L0:
mov rax, 0
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov DWORD PTR [rbp - 56], eax
jmp main_L2
main_L1:
mov rax, 17
mov DWORD PTR [rbp - 64], eax
movsxd rax, DWORD PTR [rbp - 64]
mov DWORD PTR [rbp - 56], eax
main_L2:
movsxd rax, DWORD PTR [rbp - 56]
jmp main_exit
main_exit:
mov rsp, rbp
pop rbp
ret
main ENDP
END
