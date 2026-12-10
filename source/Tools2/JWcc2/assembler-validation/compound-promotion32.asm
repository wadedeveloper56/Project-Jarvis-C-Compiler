OPTION CASEMAP:NONE
.386
.MODEL FLAT, C
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
JWCC2_DATA ENDS
.CODE
PUBLIC divide_compound
divide_compound PROC
push ebp
mov ebp, esp
sub esp, 32
mov eax, DWORD PTR [ebp + 8]
mov BYTE PTR [ebp - 1], al
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8], eax
lea eax, [ebp - 1]
mov DWORD PTR [ebp - 12], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 16], eax
mov eax, [ebp - 16]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 20], eax
mov eax, [ebp - 12]
mov edx, eax
mov al, BYTE PTR [edx]
mov BYTE PTR [ebp - 24], al
mov eax, [ebp - 20]
mov ecx, eax
movzx eax, BYTE PTR [ebp - 24]
cdq
idiv ecx
mov eax, eax
mov DWORD PTR [ebp - 28], eax
mov eax, [ebp - 28]
mov BYTE PTR [ebp - 32], al
mov eax, [ebp - 12]
mov edx, eax
movzx eax, BYTE PTR [ebp - 32]
mov edx, edx
mov BYTE PTR [edx], al
movzx eax, BYTE PTR [ebp - 32]
jmp divide_compound_exit
divide_compound_exit:
mov esp, ebp
pop ebp
ret
divide_compound ENDP
PUBLIC modulo_compound
modulo_compound PROC
push ebp
mov ebp, esp
sub esp, 32
mov eax, DWORD PTR [ebp + 8]
mov BYTE PTR [ebp - 1], al
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8], eax
lea eax, [ebp - 1]
mov DWORD PTR [ebp - 12], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 16], eax
mov eax, [ebp - 16]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 20], eax
mov eax, [ebp - 12]
mov edx, eax
mov al, BYTE PTR [edx]
mov BYTE PTR [ebp - 24], al
mov eax, [ebp - 20]
mov ecx, eax
movzx eax, BYTE PTR [ebp - 24]
cdq
idiv ecx
mov eax, edx
mov DWORD PTR [ebp - 28], eax
mov eax, [ebp - 28]
mov BYTE PTR [ebp - 32], al
mov eax, [ebp - 12]
mov edx, eax
movzx eax, BYTE PTR [ebp - 32]
mov edx, edx
mov BYTE PTR [edx], al
movzx eax, BYTE PTR [ebp - 32]
jmp modulo_compound_exit
modulo_compound_exit:
mov esp, ebp
pop ebp
ret
modulo_compound ENDP
PUBLIC signed_shift
signed_shift PROC
push ebp
mov ebp, esp
sub esp, 32
mov eax, DWORD PTR [ebp + 8]
mov BYTE PTR [ebp - 1], al
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8], eax
lea eax, [ebp - 1]
mov DWORD PTR [ebp - 12], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 16], eax
mov eax, [ebp - 16]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 20], eax
mov eax, [ebp - 12]
mov edx, eax
mov al, BYTE PTR [edx]
mov BYTE PTR [ebp - 24], al
mov eax, [ebp - 20]
mov ecx, eax
movsx eax, BYTE PTR [ebp - 24]
mov ecx, ecx
sar eax, cl
mov DWORD PTR [ebp - 28], eax
mov eax, [ebp - 28]
mov BYTE PTR [ebp - 32], al
mov eax, [ebp - 12]
mov edx, eax
movsx eax, BYTE PTR [ebp - 32]
mov edx, edx
mov BYTE PTR [edx], al
movsx eax, BYTE PTR [ebp - 32]
jmp signed_shift_exit
signed_shift_exit:
mov esp, ebp
pop ebp
ret
signed_shift ENDP
PUBLIC unsigned_shift
unsigned_shift PROC
push ebp
mov ebp, esp
sub esp, 28
mov eax, DWORD PTR [ebp + 8]
mov DWORD PTR [ebp - 4], eax
mov eax, DWORD PTR [ebp + 12]
mov DWORD PTR [ebp - 8], eax
lea eax, [ebp - 4]
mov DWORD PTR [ebp - 12], eax
lea eax, [ebp - 8]
mov DWORD PTR [ebp - 16], eax
mov eax, [ebp - 16]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 20], eax
mov eax, [ebp - 12]
mov edx, eax
mov eax, DWORD PTR [edx]
mov DWORD PTR [ebp - 24], eax
mov eax, [ebp - 20]
mov ecx, eax
mov eax, [ebp - 24]
mov ecx, ecx
shr eax, cl
mov DWORD PTR [ebp - 28], eax
mov eax, [ebp - 12]
mov edx, eax
mov eax, [ebp - 28]
mov edx, edx
mov DWORD PTR [edx], eax
mov eax, [ebp - 28]
jmp unsigned_shift_exit
unsigned_shift_exit:
mov esp, ebp
pop ebp
ret
unsigned_shift ENDP
END
