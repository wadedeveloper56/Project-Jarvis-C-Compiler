OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
.CODE
PUBLIC divide_compound
divide_compound PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 96
.allocstack 96
.endprolog
mov rax, rcx
mov BYTE PTR [rbp - 1], al
mov rax, rdx
mov DWORD PTR [rbp - 8], eax
lea rax, [rbp - 1]
mov QWORD PTR [rbp - 16], rax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 24], rax
mov rax, [rbp - 24]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 32], eax
mov rax, [rbp - 16]
mov r10, rax
mov al, BYTE PTR [r10]
mov BYTE PTR [rbp - 40], al
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movzx rax, BYTE PTR [rbp - 40]
cqo
idiv r8
mov rax, rax
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov BYTE PTR [rbp - 56], al
mov rax, [rbp - 16]
mov r10, rax
movzx rax, BYTE PTR [rbp - 56]
mov r10, r10
mov BYTE PTR [r10], al
movzx rax, BYTE PTR [rbp - 56]
jmp divide_compound_exit
divide_compound_exit:
mov rsp, rbp
pop rbp
ret
divide_compound ENDP
PUBLIC modulo_compound
modulo_compound PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 96
.allocstack 96
.endprolog
mov rax, rcx
mov BYTE PTR [rbp - 1], al
mov rax, rdx
mov DWORD PTR [rbp - 8], eax
lea rax, [rbp - 1]
mov QWORD PTR [rbp - 16], rax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 24], rax
mov rax, [rbp - 24]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 32], eax
mov rax, [rbp - 16]
mov r10, rax
mov al, BYTE PTR [r10]
mov BYTE PTR [rbp - 40], al
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movzx rax, BYTE PTR [rbp - 40]
cqo
idiv r8
mov rax, rdx
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov BYTE PTR [rbp - 56], al
mov rax, [rbp - 16]
mov r10, rax
movzx rax, BYTE PTR [rbp - 56]
mov r10, r10
mov BYTE PTR [r10], al
movzx rax, BYTE PTR [rbp - 56]
jmp modulo_compound_exit
modulo_compound_exit:
mov rsp, rbp
pop rbp
ret
modulo_compound ENDP
PUBLIC signed_shift
signed_shift PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 96
.allocstack 96
.endprolog
mov rax, rcx
mov BYTE PTR [rbp - 1], al
mov rax, rdx
mov DWORD PTR [rbp - 8], eax
lea rax, [rbp - 1]
mov QWORD PTR [rbp - 16], rax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 24], rax
mov rax, [rbp - 24]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 32], eax
mov rax, [rbp - 16]
mov r10, rax
mov al, BYTE PTR [r10]
mov BYTE PTR [rbp - 40], al
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
movsx rax, BYTE PTR [rbp - 40]
mov rcx, r8
sar rax, cl
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
mov BYTE PTR [rbp - 56], al
mov rax, [rbp - 16]
mov r10, rax
movsx rax, BYTE PTR [rbp - 56]
mov r10, r10
mov BYTE PTR [r10], al
movsx rax, BYTE PTR [rbp - 56]
jmp signed_shift_exit
signed_shift_exit:
mov rsp, rbp
pop rbp
ret
signed_shift ENDP
PUBLIC unsigned_shift
unsigned_shift PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 80
.allocstack 80
.endprolog
mov rax, rcx
mov DWORD PTR [rbp - 4], eax
mov rax, rdx
mov DWORD PTR [rbp - 8], eax
lea rax, [rbp - 4]
mov QWORD PTR [rbp - 16], rax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 24], rax
mov rax, [rbp - 24]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 32], eax
mov rax, [rbp - 16]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 40], eax
movsxd rax, DWORD PTR [rbp - 32]
mov r8, rax
mov eax, DWORD PTR [rbp - 40]
mov rcx, r8
shr rax, cl
mov DWORD PTR [rbp - 48], eax
mov rax, [rbp - 16]
mov r10, rax
mov eax, DWORD PTR [rbp - 48]
mov r10, r10
mov DWORD PTR [r10], eax
mov eax, DWORD PTR [rbp - 48]
jmp unsigned_shift_exit
unsigned_shift_exit:
mov rsp, rbp
pop rbp
ret
unsigned_shift ENDP
END
