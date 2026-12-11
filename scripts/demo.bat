@echo off
rem DriverTether one-command demo (host side).
rem Prerequisite: scripts\make-all.bat deploy (binaries + scripts on guest).
rem Copies the demo script over and runs it (~90 s, repeatable).
setlocal
set SSH_KEY=C:\Users\User\.ssh\id_ed25519
if defined DT_SSH_KEY set SSH_KEY=%DT_SSH_KEY%
scp -P 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL tests\demo.sh root@127.0.0.1:/tmp/
if errorlevel 1 (echo demo: scp failed & exit /b 1)
ssh -p 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL root@127.0.0.1 "chmod +x /tmp/tether-i2c /tmp/backend-i2c /tmp/bench-client"
if errorlevel 1 (echo demo: guest binaries missing - run scripts\make-all.bat deploy first & exit /b 1)
ssh -p 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL root@127.0.0.1 "sh /tmp/demo.sh"
