@echo off
rem Starts the web bridge. Edit the chdkptp path if yours is elsewhere. Needs Python 3.8+ (the "py" launcher).
cd /d "%~dp0"
py bridge.py --chdkptp "C:\Users\Admin\Music\chdkptp-r1528\chdkptp.exe" %*
pause
