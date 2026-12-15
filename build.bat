@echo off
cd /d "%~dp0"
cl /nologo /std:c++17 /EHsc /utf-8 /DUNICODE /D_UNICODE main.cpp /Fe:Lab2.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comdlg32.lib
if errorlevel 1 exit /b 1
echo Build OK: Lab2.exe
