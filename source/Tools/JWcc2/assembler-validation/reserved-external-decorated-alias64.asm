OPTION CASEMAP:NONE
EXTERN _add:PROC
ALIAS <__jwcc2_external_add> = <_add>
.CODE
PUBLIC caller
caller PROC
sub rsp, 40
call __jwcc2_external_add
add rsp, 40
ret
caller ENDP
END
