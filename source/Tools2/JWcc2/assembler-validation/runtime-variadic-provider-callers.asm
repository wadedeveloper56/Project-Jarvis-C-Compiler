OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
EXTERN consume_signed:PROC
EXTERN consume_unsigned:PROC
.CODE
PUBLIC invoke_signed
invoke_signed PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 128
.allocstack 128
.endprolog
lea rax, consume_signed
mov QWORD PTR [rbp - 8], rax
mov rax, 1
mov DWORD PTR [rbp - 16], eax
mov rax, 2
mov DWORD PTR [rbp - 24], eax
mov rax, 3
mov DWORD PTR [rbp - 32], eax
mov rax, 4
mov DWORD PTR [rbp - 40], eax
mov rax, 1
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
neg rax
mov DWORD PTR [rbp - 56], eax
movsxd rax, DWORD PTR [rbp - 56]
mov BYTE PTR [rbp - 64], al
movsx rax, BYTE PTR [rbp - 64]
mov DWORD PTR [rbp - 72], eax
movsxd rax, DWORD PTR [rbp - 72]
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
mov DWORD PTR [rbp - 80], eax
movsxd rax, DWORD PTR [rbp - 80]
jmp invoke_signed_exit
invoke_signed_exit:
mov rsp, rbp
pop rbp
ret
invoke_signed ENDP
PUBLIC invoke_unsigned
invoke_unsigned PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 112
.allocstack 112
.endprolog
lea rax, consume_unsigned
mov QWORD PTR [rbp - 8], rax
mov rax, 1
mov DWORD PTR [rbp - 16], eax
mov rax, 2
mov DWORD PTR [rbp - 24], eax
mov rax, 3
mov DWORD PTR [rbp - 32], eax
mov rax, 4
mov DWORD PTR [rbp - 40], eax
mov rax, 1
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
neg rax
mov DWORD PTR [rbp - 56], eax
movsxd rax, DWORD PTR [rbp - 56]
mov DWORD PTR [rbp - 64], eax
mov eax, DWORD PTR [rbp - 64]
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
mov DWORD PTR [rbp - 72], eax
movsxd rax, DWORD PTR [rbp - 72]
jmp invoke_unsigned_exit
invoke_unsigned_exit:
mov rsp, rbp
pop rbp
ret
invoke_unsigned ENDP
PUBLIC main
main PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 160
.allocstack 160
.endprolog
lea rax, invoke_signed
mov QWORD PTR [rbp - 8], rax
mov rax, [rbp - 8]
call rax
mov DWORD PTR [rbp - 16], eax
mov rax, 1
mov DWORD PTR [rbp - 24], eax
movsxd rax, DWORD PTR [rbp - 24]
neg rax
mov DWORD PTR [rbp - 32], eax
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 16]
cmp rax, r8
sete al
movzx rax, al
mov DWORD PTR [rbp - 40], eax
movsxd rax, DWORD PTR [rbp - 40]
cmp rax, 0
jne main_L0
jmp main_L1
main_L1:
mov rax, 0
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov DWORD PTR [rbp - 56], eax
jmp main_L2
main_L0:
lea rax, invoke_unsigned
mov QWORD PTR [rbp - 64], rax
mov rax, [rbp - 64]
call rax
mov DWORD PTR [rbp - 72], eax
mov rax, 1
mov DWORD PTR [rbp - 80], eax
movsxd rax, DWORD PTR [rbp - 80]
neg rax
mov DWORD PTR [rbp - 88], eax
movsxd rax, DWORD PTR [rbp - 88]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 72]
cmp rax, r8
sete al
movzx rax, al
mov DWORD PTR [rbp - 96], eax
movsxd rax, DWORD PTR [rbp - 96]
cmp rax, 0
setne al
movzx rax, al
mov DWORD PTR [rbp - 56], eax
main_L2:
movsxd rax, DWORD PTR [rbp - 56]
cmp rax, 0
jne main_L3
jmp main_L4
main_L3:
mov rax, 0
mov DWORD PTR [rbp - 104], eax
movsxd rax, DWORD PTR [rbp - 104]
mov DWORD PTR [rbp - 112], eax
jmp main_L5
main_L4:
mov rax, 11
mov DWORD PTR [rbp - 120], eax
movsxd rax, DWORD PTR [rbp - 120]
mov DWORD PTR [rbp - 112], eax
main_L5:
movsxd rax, DWORD PTR [rbp - 112]
jmp main_exit
main_exit:
mov rsp, rbp
pop rbp
ret
main ENDP
END
