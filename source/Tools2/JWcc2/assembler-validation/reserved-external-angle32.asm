.386
.MODEL FLAT
EXTERN <add>:PROC
.CODE
caller PROC
call <add>
ret
caller ENDP
END
