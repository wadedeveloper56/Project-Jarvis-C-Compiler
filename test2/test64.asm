OPTION CASEMAP:NONE
OPTION PROLOGUE:NONE
OPTION EPILOGUE:NONE
.DATA
ALIGN 4
PUBLIC u
u DB 4 DUP (0)
ALIGN 4
PUBLIC x
x DD 5
ALIGN 4
PUBLIC m
m DB 4 DUP (0)
.CODE
PUBLIC func1
func1 PROC FRAME
push rbp
.pushreg rbp
mov rbp, rsp
.setframe rbp, 0
sub rsp, 48
.allocstack 48
.endprolog
mov rax, 9
mov DWORD PTR [rbp - 8], eax
movsxd rax, DWORD PTR [rbp - 8]
jmp func1_exit
func1_exit:
mov rsp, rbp
pop rbp
ret
func1 ENDP
END
