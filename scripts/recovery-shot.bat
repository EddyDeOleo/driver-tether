@echo off
rem DriverTether recovery shot (host side): one hang + respawn in ~15 s.
rem Prerequisite: scripts\make-all.bat deploy (binaries + scripts on guest).
rem Copies the guest script over and runs it (repeatable).
setlocal
set SSH_KEY=C:\Users\User\.ssh\id_ed25519
if defined DT_SSH_KEY set SSH_KEY=%DT_SSH_KEY%
scp -P 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL tests\recovery-shot.sh root@127.0.0.1:/tmp/
if errorlevel 1 (echo recovery-shot: scp failed & exit /b 1)
ssh -p 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL root@127.0.0.1 "chmod +x /tmp/tether-i2c /tmp/backend-i2c /tmp/bench-client"
if errorlevel 1 (echo recovery-shot: guest binaries missing - run scripts\make-all.bat deploy first & exit /b 1)
ssh -p 2222 -i %SSH_KEY% -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL root@127.0.0.1 "sh /tmp/recovery-shot.sh"
