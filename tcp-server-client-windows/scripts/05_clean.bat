@echo off 
echo Cleaning compiled files... 
del ..\server\server.exe 2>nul 
del ..\client\client.exe 2>nul 
del server_stats.txt 2>nul 
echo Cleanup complete 
pause 
