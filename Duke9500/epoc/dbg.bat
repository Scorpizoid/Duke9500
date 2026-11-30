@echo off
rem dbg.bat - Duke9500: compiles one C file to assembler with abld's flags and -Q, which prints
rem each function's name as GCC starts on it. After a compiler crash, the last name printed is
rem the function it crashed in. Warnings are off so the names stay readable.
rem Output: dbg_<file>.txt, dbg_<file>.s, and cc1.exe.core if the compiler crashed.
rem
rem   dbg engine                  (name without .c, -O like abld)
rem   dbg engine -O -fno-inline   (other flags, up to 4)

set EPOC=..\..\..\Symbian\7.0s\S80_DP2_0_SDK\EPOC32
set PATH=C:\Symbian\7.0s\S80_DP2_0_SDK\EPOC32\gcc\bin;%PATH%
set SRC=..\..\..\DUKE9500\DUKE9500
set INC=-I "%SRC%" -I- -I "%EPOC%\INCLUDE" -I "%EPOC%\INCLUDE\LIBC" -include "%EPOC%\INCLUDE\VARIANT\SYMBIAN_OS_V7.0S.HRH"
set DEFS=-DNDEBUG -D_UNICODE -D__SYMBIAN32__ -D__GCC32__ -D__EPOC32__ -D__MARM__ -D__MARM_ARMI__ -D__EXE__
set OPT=-O
if not "%2"=="" set OPT=%2 %3 %4 %5
if "%1"=="" goto usage

if exist cc1.exe.core del cc1.exe.core
if exist dbg_%1.s del dbg_%1.s
echo dbg: %1.c with %OPT%
gcc -Q -fomit-frame-pointer -march=armv4t -mthumb-interwork -S -nostdinc -w %OPT% -fno-strict-aliasing %DEFS% %INC% -o dbg_%1.s "%SRC%\%1.c" > dbg_%1.txt 2>&1
echo dbg: exit code %errorlevel%
type dbg_%1.txt
if exist cc1.exe.core type cc1.exe.core
goto end

:usage
echo usage: dbg engine [flags]

:end
