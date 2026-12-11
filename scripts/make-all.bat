@echo off
REM make-all.bat - authoritative build/test driver (no `make` on this host).
REM Usage: make-all.bat all ^| deploy ^| test ^| clean
REM   all    - build every binary into %BUILD_DIR% (default build)
REM   deploy - all + copy binaries, test scripts and isend utils to the VM
REM   test   - deploy + run /tmp/run_all.sh on the guest
REM   clean  - remove build outputs
REM Env overrides: BUILD_DIR, ISEND_DIR (default SDK x86_64/bin).
setlocal
if "%~1"=="" goto usage
if /i "%~1"=="all" goto all
if /i "%~1"=="deploy" goto deploy
if /i "%~1"=="test" goto test
if /i "%~1"=="clean" goto clean
:usage
echo Usage: make-all.bat all ^| deploy ^| test ^| clean
exit /b 2
:all
if not defined BUILD_DIR set "BUILD_DIR=build"
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"
echo [all] tether-i2c
call scripts\build.bat src\tether-i2c\main.c "%BUILD_DIR%\tether-i2c" src\tether-i2c\fwd.c src\tether-i2c\sup.c src\tether-i2c\watch.c
if errorlevel 1 exit /b 1
echo [all] backend-i2c
call scripts\build.bat src\backend-i2c\backend-i2c.c "%BUILD_DIR%\backend-i2c" -li2c-master -lsecpol
if errorlevel 1 exit /b 1
echo [all] a1_client
call scripts\build.bat tests\a1_client.c "%BUILD_DIR%\a1_client"
if errorlevel 1 exit /b 1
echo [all] bench-client
call scripts\build.bat src\bench-client\bench-client.c "%BUILD_DIR%\bench-client"
if errorlevel 1 exit /b 1
echo [all] t11_client
call scripts\build.bat tests\t11_client.c "%BUILD_DIR%\t11_client"
if errorlevel 1 exit /b 1
echo [all] tetherctl
call scripts\build.bat src\tetherctl\tetherctl.c "%BUILD_DIR%\tetherctl"
if errorlevel 1 exit /b 1
echo [all] OK
exit /b 0
:deploy
call :all
if errorlevel 1 exit /b 1
if not defined QNXVM_SSH_HOST set "QNXVM_SSH_HOST=127.0.0.1"
if not defined QNXVM_SSH_PORT set "QNXVM_SSH_PORT=2222"
if not defined QNXVM_SSH_USER set "QNXVM_SSH_USER=root"
if not defined QNXVM_SSH_KEY set "QNXVM_SSH_KEY=C:\Users\User\.ssh\id_ed25519"
REM scp onto a running guest binary fails: clean first (Day 1 lesson).
ssh -p %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %QNXVM_SSH_USER%@%QNXVM_SSH_HOST% "sh /tmp/cleanup.sh 2>/dev/null; rm -f /tmp/tether-i2c /tmp/stub-i2c /tmp/a1_client /tmp/backend-i2c /tmp/bench-client /tmp/t11_client /tmp/tetherctl /tmp/isend /tmp/isendrecv"
if not defined ISEND_DIR set "ISEND_DIR=C:\Users\User\qnx800\target\qnx\x86_64\bin"
call scripts\deploy.bat "%BUILD_DIR%\tether-i2c" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%BUILD_DIR%\backend-i2c" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%BUILD_DIR%\a1_client" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%BUILD_DIR%\bench-client" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%BUILD_DIR%\t11_client" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%BUILD_DIR%\tetherctl" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%ISEND_DIR%\isend" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat "%ISEND_DIR%\isendrecv" /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\run_all.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\cleanup.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-a1.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-m2-smoke.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\pidof.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t03.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t04.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t05.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t06.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t07.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat scripts\faultforge.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t01.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t11.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-t14.sh /tmp
if errorlevel 1 exit /b 1
call scripts\deploy.bat tests\test-stability.sh /tmp
if errorlevel 1 exit /b 1
REM scp creates mode 644: leave the guest runnable (else Permission denied).
ssh -p %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %QNXVM_SSH_USER%@%QNXVM_SSH_HOST% "chmod +x /tmp/tether-i2c /tmp/backend-i2c /tmp/a1_client /tmp/bench-client /tmp/t11_client /tmp/tetherctl /tmp/isend /tmp/isendrecv"
if errorlevel 1 exit /b 1
echo [deploy] OK
exit /b 0
:test
call :deploy
if errorlevel 1 exit /b 1
if not defined QNXVM_SSH_HOST set "QNXVM_SSH_HOST=127.0.0.1"
if not defined QNXVM_SSH_PORT set "QNXVM_SSH_PORT=2222"
if not defined QNXVM_SSH_USER set "QNXVM_SSH_USER=root"
if not defined QNXVM_SSH_KEY set "QNXVM_SSH_KEY=C:\Users\User\.ssh\id_ed25519"
ssh -p %QNXVM_SSH_PORT% -i "%QNXVM_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %QNXVM_SSH_USER%@%QNXVM_SSH_HOST% "sh /tmp/run_all.sh"
exit /b %ERRORLEVEL%
:clean
if not defined BUILD_DIR set "BUILD_DIR=build"
if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
echo [clean] OK
exit /b 0
