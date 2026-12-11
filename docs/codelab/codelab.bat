@echo off
rem Codelab driver (run from docs\codelab).
rem   codelab.bat build      - build all step binaries into build-cl\
rem   codelab.bat deploy     - build + copy binaries and step scripts to /tmp
rem   codelab.bat run N      - deploy + run step N (1-5) on the guest
rem   codelab.bat clean      - remove build-cl\
rem Env overrides: QNXSDP, CL_SSH_KEY, CL_SSH_HOST, CL_SSH_PORT, CL_SSH_USER.
setlocal
if "%~1"=="" goto usage
if /i "%~1"=="build" goto build
if /i "%~1"=="deploy" goto deploy
if /i "%~1"=="run" goto run
if /i "%~1"=="clean" goto clean
:usage
echo Usage: codelab.bat build ^| deploy ^| run N ^| clean   (from docs\codelab)
exit /b 2
:build
if not defined QNXSDP set "QNXSDP=C:\Users\User\qnx800"
if not exist build-cl mkdir build-cl
call "%QNXSDP%\qnxsdp-env.bat" >NUL
@echo off
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\mini_rm.c -o build-cl\cl_mini_rm
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\mini_client.c -o build-cl\cl_mini_client
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\hung_rm.c -o build-cl\cl_hung_rm
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\rm_tmo.c -o build-cl\cl_rm_tmo
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\hung_srv.c -o build-cl\cl_hung_srv
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\timeout_client.c -o build-cl\cl_timeout_client
if errorlevel 1 exit /b 1
qcc -Vgcc_ntox86_64 -Wall -Wextra -std=gnu11 code\rescue.c -o build-cl\cl_rescue
if errorlevel 1 exit /b 1
echo [build] OK
exit /b 0
:deploy
call :build
if errorlevel 1 exit /b 1
if not defined CL_SSH_HOST set "CL_SSH_HOST=127.0.0.1"
if not defined CL_SSH_PORT set "CL_SSH_PORT=2222"
if not defined CL_SSH_USER set "CL_SSH_USER=root"
if not defined CL_SSH_KEY set "CL_SSH_KEY=C:\Users\User\.ssh\id_ed25519"
ssh -p %CL_SSH_PORT% -i "%CL_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %CL_SSH_USER%@%CL_SSH_HOST% "slay -9 cl_mini_rm cl_hung_rm cl_hung_srv cl_rescue 2>/dev/null; sleep 1; slay -9 cl_rm_tmo cl_timeout_client cl_mini_client 2>/dev/null; sleep 1; rm -f /tmp/cl_mini_rm /tmp/cl_mini_client /tmp/cl_hung_rm /tmp/cl_rm_tmo /tmp/cl_hung_srv /tmp/cl_timeout_client /tmp/cl_rescue"
scp -P %CL_SSH_PORT% -i "%CL_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL build-cl\cl_mini_rm build-cl\cl_mini_client build-cl\cl_hung_rm build-cl\cl_rm_tmo build-cl\cl_hung_srv build-cl\cl_timeout_client build-cl\cl_rescue scripts\step1.sh scripts\step2.sh scripts\step3.sh scripts\step4.sh scripts\step5.sh %CL_SSH_USER%@%CL_SSH_HOST%:/tmp/
if errorlevel 1 (echo [deploy] scp failed & exit /b 1)
ssh -p %CL_SSH_PORT% -i "%CL_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %CL_SSH_USER%@%CL_SSH_HOST% "chmod +x /tmp/cl_mini_rm /tmp/cl_mini_client /tmp/cl_hung_rm /tmp/cl_rm_tmo /tmp/cl_hung_srv /tmp/cl_timeout_client /tmp/cl_rescue"
if errorlevel 1 exit /b 1
echo [deploy] OK
exit /b 0
:run
if "%~2"=="" (echo Usage: codelab.bat run N   [N = 1..5] & exit /b 2)
if not defined CL_SSH_HOST set "CL_SSH_HOST=127.0.0.1"
if not defined CL_SSH_PORT set "CL_SSH_PORT=2222"
if not defined CL_SSH_USER set "CL_SSH_USER=root"
if not defined CL_SSH_KEY set "CL_SSH_KEY=C:\Users\User\.ssh\id_ed25519"
call :deploy
if errorlevel 1 exit /b 1
ssh -p %CL_SSH_PORT% -i "%CL_SSH_KEY%" -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL %CL_SSH_USER%@%CL_SSH_HOST% "sh /tmp/step%~2.sh"
exit /b 0
:clean
if exist build-cl rmdir /s /q build-cl
echo [clean] OK
exit /b 0
