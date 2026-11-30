@echo off
rem flagtest.bat - Duke9500: names the function where cc1 overflows its stack at -O2, then
rem compiles the file again with one optimisation turned off at a time, to find a flag that cures it.
rem Each compile can take a while. "compile error" on a flag can mean this GCC doesn't have that flag.
rem
rem   flagtest engine        (name without .c)

set EPOC=..\..\..\Symbian\7.0s\S80_DP2_0_SDK\EPOC32
set PATH=C:\Symbian\7.0s\S80_DP2_0_SDK\EPOC32\gcc\bin;%PATH%
set SRC=..\..\..\DUKE9500\DUKE9500
set INC=-I "%SRC%" -I- -I "%EPOC%\INCLUDE" -I "%EPOC%\INCLUDE\LIBC" -include "%EPOC%\INCLUDE\VARIANT\SYMBIAN_OS_V7.0S.HRH"
set DEFS=-DNDEBUG -D_UNICODE -D__SYMBIAN32__ -D__GCC32__ -D__EPOC32__ -D__MARM__ -D__MARM_ARMI__ -D__EXE__
set CC=gcc -fomit-frame-pointer -march=armv4t -mthumb-interwork -S -nostdinc -w -fno-strict-aliasing %DEFS% %INC% -o ft.s
if "%1"=="" goto usage
set FILE=%1

echo flagtest: finding the function
%CC% -Q -O2 "%SRC%\%FILE%.c" > ft.txt 2>&1
type ft.txt
echo.

call :one -O2 -fno-inline
call :one -O2 -fno-cse-follow-jumps
call :one -O2 -fno-cse-skip-blocks
call :one -O2 -fno-rerun-cse-after-loop
call :one -O2 -fno-expensive-optimizations
call :one -O2 -fno-gcse
call :one -O2 -fno-strength-reduce
call :one -O2 -fno-thread-jumps
call :one -O2 -fno-schedule-insns
call :one -O2 -fno-schedule-insns2
call :one -O2 -fno-regmove
call :one -O2 -fno-caller-saves
call :one -O2 -fno-defer-pop
call :one -O -fno-inline
call :one -O -fno-thread-jumps
call :one -O -fno-defer-pop
if exist cc1.exe.core del cc1.exe.core
if exist ft.s del ft.s
goto end

:one
%CC% %1 %2 "%SRC%\%FILE%.c" > ft.txt 2>&1
if errorlevel 1 goto bad
echo %1 %2: OK
goto :eof
:bad
%SystemRoot%\system32\find.exe "STACK_OVERFLOW" ft.txt > nul
if errorlevel 1 goto err
echo %1 %2: CRASH
goto :eof
:err
echo %1 %2: compile error
type ft.txt
goto :eof

:usage
echo usage: flagtest engine

:end
