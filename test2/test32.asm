OPTION CASEMAP:NONE
.386
.MODEL FLAT, C
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
ALIGN 4
PUBLIC u
u DB 4 DUP (0)
ALIGN 4
PUBLIC x
x DD 5
ALIGN 4
PUBLIC m
m DB 4 DUP (0)
JWCC2_DATA ENDS
.CODE
PUBLIC func1
func1 PROC
push ebp
mov ebp, esp
sub esp, 4
mov eax, 9
mov DWORD PTR [ebp - 4], eax
mov eax, [ebp - 4]
jmp func1_exit
func1_exit:
mov esp, ebp
pop ebp
ret
func1 ENDP
END
