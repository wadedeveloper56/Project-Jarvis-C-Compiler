.386
.MODEL FLAT
EXTERN _add:PROC
ALIAS <__jwcc2_external_add> = <_add>
.CODE
PUBLIC caller
caller PROC
push 2
push 1
call __jwcc2_external_add
add esp, 8
ret
caller ENDP
END
