@echo off 
echo Compiling Server and Client... 
echo. 
echo Compiling server... 
cd ..\server 
call compile.bat 
echo. 
echo Compiling client... 
cd ..\client 
call compile.bat 
echo. 
echo Compilation complete 
pause 
