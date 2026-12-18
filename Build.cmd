@echo off
cd /d "%~dp0"
clang -O2 -std=c11 -D_CRT_SECURE_NO_WARNINGS -D_DLL -D_MT -ffp-contract=off -fno-vectorize -fno-slp-vectorize -mno-avx -mno-avx2 -mno-fma "-Wl,/nodefaultlib:libcmt,msvcrt.lib" main.c ai.c renju.c pvsearch.c threat.c -o renju.exe
if errorlevel 1 exit /b 1
echo Built renju.exe
