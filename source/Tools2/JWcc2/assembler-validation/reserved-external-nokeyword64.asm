OPTION CASEMAP:NONE
OPTION NOKEYWORD:<add>
EXTERN add:PROC
.CODE
PUBLIC caller
caller PROC
sub rsp, 40
call add
add rsp, 40
ret
caller ENDP
END
