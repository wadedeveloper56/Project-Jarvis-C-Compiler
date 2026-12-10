.386
.MODEL FLAT
EXTERN __jwcc2_external_add:PROC
ALIAS <add> = <__jwcc2_external_add>
.CODE
caller PROC
call __jwcc2_external_add
ret
caller ENDP
END
