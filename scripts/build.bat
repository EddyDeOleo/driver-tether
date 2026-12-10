@echo off
REM build.bat - compile one C file with the QNX 8.0 toolchain.
REM Usage: build.bat ^<source.c^> ^<output_name^> [extra qcc args...]
REM Env overrides:
REM   QNX_SDP_ENV - activation script (default C:\Users\User\qnx800\qnxsdp-env.bat)
REM   QCC_TARGET  - qcc -V value (default gcc_ntox86_64)
REM   QCC_FLAGS   - compile flags (default -Wall -Wextra -std=gnu11)
setlocal EnableDelayedExpansion
if "%~1"=="" (
  echo Usage: build.bat ^<source.c^> ^<output_name^> [extra qcc args...]
  exit /b 2
)
if "%~2"=="" (
  echo Usage: build.bat ^<source.c^> ^<output_name^> [extra qcc args...]
  exit /b 2
)
if not defined QNX_SDP_ENV set "QNX_SDP_ENV=C:\Users\User\qnx800\qnxsdp-env.bat"
if not defined QCC_TARGET set "QCC_TARGET=gcc_ntox86_64"
if not defined QCC_FLAGS set "QCC_FLAGS=-Wall -Wextra -std=gnu11"
set "SRC=%~1"
set "OUT=%~2"
REM Collect args 3..N verbatim (flags must NOT be quoted).
set "EXTRA="
set /a N=0
for %%A in (%*) do (
  set /a N+=1
  if !N! GTR 2 set "EXTRA=!EXTRA! %%A"
)
if not exist "%SRC%" (
  echo build.bat: source not found: "%SRC%"
  exit /b 2
)
call "%QNX_SDP_ENV%" >NUL
@echo off
if errorlevel 1 (
  echo build.bat: failed to activate "%QNX_SDP_ENV%"
  exit /b 1
)
echo qcc -V%QCC_TARGET% %QCC_FLAGS% "%SRC%" -o "%OUT%"%EXTRA%
qcc -V%QCC_TARGET% %QCC_FLAGS% "%SRC%" -o "%OUT%"%EXTRA%
exit /b %ERRORLEVEL%
