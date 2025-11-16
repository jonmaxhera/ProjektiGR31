@echo off 
title TCP Server 
cd ..\server 
echo Starting TCP Server... 
echo Default: 127.0.0.1:8080 
echo. 
server.exe 127.0.0.1 8080 
pause 
