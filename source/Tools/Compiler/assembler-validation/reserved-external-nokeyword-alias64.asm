OPTION CASEMAP:NONE
OPTION NOKEYWORD:<add>
EXTERN add:PROC
ALIAS <__jwcc2_external_add> = <add>
OPTION KEYWORD:<add>
.CODE
PUBLIC caller
caller PROC
sub rsp, 40
call __jwcc2_external_add
add rsp, 40
ret
caller ENDP
END
