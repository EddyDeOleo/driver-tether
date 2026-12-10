@echo off
REM deploy.bat - copy a file to the QNX VM and optionally run it.
REM Usage:
REM   deploy.bat ^<local_file^> [remote_dir] [run [remote_args...]]
REM   deploy.bat ^<local_file^> run [remote_args...]
REM Env overrides:
REM   QNXVM_SSH_HOST (default 127.0.0.1), QNXVM_SSH_PORT (default 2222)
REM   QNXVM_SSH_USER (default root), QNXVM_SSH_KEY (default C:\Users\User\.ssh\id_ed25519)
REM   QNXVM_REMOTE_DIR (default /tmp)
REM   QNXVM_SSH_OPTS (default "-o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL")
setlocal EnableDelayedExpansion
if "%~1"=="" (
  echo Usage: deploy.bat ^<local_file^> [remote_dir] [run [remote_args...]]
  exit /b 2
)
if not defined QNXVM_SSH_HOST set "QNXVM_SSH_HOST=127.0.0.1"
if not defined QNXVM_SSH_PORT set "QNXVM_SSH_PORT=2222"
if not defined QNXVM_SSH_USER set "QNXVM_SSH_USER=root"
if not defined QNXVM_SSH_KEY set "QNXVM_SSH_KEY=C:\Users\User\.ssh\id_ed25519"
if not defined QNXVM_REMOTE_DIR set "QNXVM_REMOTE_DIR=/tmp"
if not defined QNXVM_SSH_OPTS set "QNXVM_SSH_OPTS=-o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL"
set "LOCAL=%~1"
set "BASE=%~nx1"
set "RDIR=%QNXVM_REMOTE_DIR%"
set "MODE=copy"
set "RARGS="
REM Parse tokens 2..N: first non-run token is remote_dir, "run" switches to run mode.
set /a N=0
for %%A in (%*) do (
  set /a N+=1
  if !N! GTR 1 (
    if /i "%%~A"=="run" (
      set "MODE=run"
    ) else (
      if "!MODE!"=="run" (
        set "RARGS=!RARGS! %%A"
      ) else (
        if not defined SEEN_RDIR (
          set "RDIR=%%~A"
          set "SEEN_RDIR=1"
        )
      )
    )
  )
)
if not exist "%LOCAL%" (
  echo deploy.bat: local file not found: "%LOCAL%"
  exit /b 2
)
echo scp -P %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" "%LOCAL%" %QNXVM_SSH_USER%@%QNXVM_SSH_HOST%:%RDIR%/
scp -P %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" %QNXVM_SSH_OPTS% "%LOCAL%" %QNXVM_SSH_USER%@%QNXVM_SSH_HOST%:%RDIR%/
if errorlevel 1 (
  echo deploy.bat: scp failed
  exit /b 1
)
if "%MODE%"=="run" (
  echo --- running %RDIR%/%BASE%%RARGS% on guest ---
  ssh -p %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" %QNXVM_SSH_OPTS% %QNXVM_SSH_USER%@%QNXVM_SSH_HOST% "chmod +x '%RDIR%/%BASE%' && '%RDIR%/%BASE%'%RARGS%; echo DT_EXIT:$?"
  exit /b 0
)
echo deployed to %QNXVM_SSH_USER%@%QNXVM_SSH_HOST%:%RDIR%/%BASE%
exit /b 0
