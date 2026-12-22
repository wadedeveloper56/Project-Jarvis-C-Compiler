OPTION CASEMAP:NONE
.386
.MODEL FLAT, C
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
ALIAS <add> = <__jwcc2_masm_proc_add>
JWCC2_DATA ENDS
.CODE
PUBLIC __jwcc2_masm_proc_add
__jwcc2_masm_proc_add PROC
push ebp
mov ebp, esp
sub esp, 28
mov eax, DWORD PTR [ebp + 8]
mov DWORD PTR [ebp - 4], eax
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8], eax
lea eax, [ebp - 4]
mov DWORD PTR [ebp - 12], eax
mov eax, [ebp - 12]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 16], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 20], eax
mov eax, [ebp - 20]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 24], eax
mov eax, [ebp - 24]
mov ecx, eax
mov eax, [ebp - 16]
add eax, ecx
mov DWORD PTR [ebp - 28], eax
mov eax, [ebp - 28]
jmp add_exit
add_exit:
mov esp, ebp
pop ebp
ret
__jwcc2_masm_proc_add ENDP
END
