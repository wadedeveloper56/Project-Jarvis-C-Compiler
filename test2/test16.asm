OPTION CASEMAP:NONE
.386
OPTION SEGMENT:USE16
.MODEL SMALL
.STACK 100h

DGROUP GROUP JWCC2_DATA
JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'
ALIGN 2
PUBLIC u
u DB 2 DUP (0)
ALIGN 2
PUBLIC x
x DW 5
ALIGN 2
PUBLIC m
m DB 2 DUP (0)
JWCC2_DATA ENDS

.CODE
PUBLIC func1
func1 PROC
push bp
mov bp, sp
sub sp, 4
mov WORD PTR [bp - 2], bx
mov ax, 9
mov WORD PTR [bp - 4], ax
mov ax, [bp - 4]
jmp func1_exit
func1_exit:
mov bx, WORD PTR [bp - 2]
mov sp, bp
pop bp
ret
func1 ENDP
END
