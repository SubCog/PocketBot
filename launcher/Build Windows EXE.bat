@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>&1
if not %errorlevel%==0 (
  echo Python launcher not found. Install Python 3.10+ and try again.
  pause
  exit /b 1
)
py -3 -m pip install --upgrade pyinstaller
if not %errorlevel%==0 (
  echo Failed to install PyInstaller.
  pause
  exit /b 1
)
py -3 -m PyInstaller --noconfirm --clean PocketBot.spec
if not %errorlevel%==0 (
  echo Build failed.
  pause
  exit /b 1
)
echo.
echo Finished: dist\PocketBot_Launcher.exe
pause
