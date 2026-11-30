@echo off
rem o2.bat - Duke9500: recompile chosen source files with -O2 and put the objects into the abld build
rem tree (the S80v2 SDK builds urel at -O, and the .mmp cannot set per-file flags).
rem
rem   abld build armi urel duke9500     normal build (everything at -O)
rem   o2                                recompile the DEFAULT files below with -O2
rem   abld build armi urel duke9500     relinks duke9500.exe with the optimised objects
rem
rem   o2 engine draw         only these files (names without .c, up to 9)
rem   o2 render / o2 draw / o2 logic    only that group (see G_* below)
rem   o2 -O3 engine           another optimisation level, for the default files or the listed ones
rem   o2 undo                delete the optimised objects of the default files (o2 undo engine: just that one);
rem                          the next abld build recompiles them at -O
rem
rem Run it from this epoc folder, like abld. NOTE: whenever one of these files (or a header it uses) changes,
rem abld recompiles it at -O again - run o2 again after such a build.
rem Same command line as the abld makefile (DUKE9500.ARMI), plus the optimisation flags.
rem
rem Same flags as Quake9500. display_epoc and the menus stay at -O.
rem Release build = abld build, o2, abld build.

set G_RENDER=engine draw
set G_DRAW=cache tiles fixedPoint_math filesystem fx_epoc midi_epoc
set G_LOGIC=actors sector player gamedef game
set DEFAULT=%G_RENDER% %G_DRAW% %G_LOGIC% armrt

set EPOC=..\..\..\Symbian\7.0s\S80_DP2_0_SDK\EPOC32
set PATH=C:\Symbian\7.0s\S80_DP2_0_SDK\EPOC32\gcc\bin;%PATH%
set SRC=..\..\..\DUKE9500\DUKE9500
set BLD=%EPOC%\BUILD\DUKE9500\DUKE9500\EPOC\DUKE9500\ARMI\UREL
set INC=-I "%SRC%" -I- -I "%EPOC%\INCLUDE" -I "%EPOC%\INCLUDE\LIBC" -include "%EPOC%\INCLUDE\VARIANT\SYMBIAN_OS_V7.0S.HRH"
set DEFS=-DNDEBUG -D_UNICODE -D__SYMBIAN32__ -D__GCC32__ -D__EPOC32__ -D__MARM__ -D__MARM_ARMI__ -D__EXE__

set MODE=build
set OPT=-O2
if "%1"=="undo" goto isundo
set ARG=x%1
if "%ARG:~0,3%"=="x-O" goto isopt
goto files
:isundo
set MODE=undo
shift
goto files
:isopt
set OPT=%1
shift
:files
set FILES=%DEFAULT%
if not "%1"=="" set FILES=%1 %2 %3 %4 %5 %6 %7 %8 %9
if "%1"=="render" set FILES=%G_RENDER%
if "%1"=="draw" set FILES=%G_DRAW%
if "%1"=="logic" set FILES=%G_LOGIC%

if "%MODE%"=="undo" goto undo
if not exist "%BLD%\" goto nobuild

for %%f in (%FILES%) do (
  echo o2: %%f.c with %OPT%
  gcc -s -fomit-frame-pointer -march=armv4t -mthumb-interwork -pipe -c -nostdinc -Wall -Wno-ctor-dtor-privacy -Wno-unknown-pragmas %OPT% -fno-strict-aliasing %DEFS% %INC% -o "%BLD%\%%f.o" "%SRC%\%%f.c"
  if errorlevel 1 goto failed
)
echo o2: done. Now run:  abld build armi urel duke9500
goto end

:undo
for %%f in (%FILES%) do (
  if exist "%BLD%\%%f.o" del "%BLD%\%%f.o"
  echo o2: removed %%f.o
)
echo o2: run abld build armi urel duke9500 to recompile them at -O
goto end

:nobuild
echo o2: build folder not found - run "abld build armi urel duke9500" first
goto end

:failed
echo o2: COMPILE FAILED - fix the error above, or run "o2 undo"

:end
