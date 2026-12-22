OPTION CASEMAP:NONE
OPTION NOKEYWORD:<add>
EXTERN __jwcc2_external_add:PROC
.CODE
PUBLIC caller
caller PROC
sub rsp, 40
call __jwcc2_external_add
add rsp, 40
ret
caller ENDP
OPTION KEYWORD:<add>
ALIAS <__jwcc2_external_add> = <add>
END
