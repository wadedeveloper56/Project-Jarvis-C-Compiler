OPTION CASEMAP:NONE
EXTERN __jwcc2_external_add:PROC
ALIAS <add> = <__jwcc2_external_add>
.CODE
PUBLIC caller
caller PROC
sub rsp, 40
call __jwcc2_external_add
add rsp, 40
ret
caller ENDP
END
