OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
ALIAS <add> = <__jwcc2_masm_proc_add>
.CODE
PUBLIC __jwcc2_masm_proc_add
__jwcc2_masm_proc_add PROC FRAME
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
mov rax, [rbp - 16]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 24], eax
lea rax, [rbp - 8]
mov QWORD PTR [rbp - 32], rax
mov rax, [rbp - 32]
mov r10, rax
mov eax, DWORD PTR [r10]
mov DWORD PTR [rbp - 40], eax
movsxd rax, DWORD PTR [rbp - 40]
mov r8, rax
movsxd rax, DWORD PTR [rbp - 24]
add rax, r8
mov DWORD PTR [rbp - 48], eax
movsxd rax, DWORD PTR [rbp - 48]
jmp add_exit
add_exit:
mov rsp, rbp
pop rbp
ret
__jwcc2_masm_proc_add ENDP
END
