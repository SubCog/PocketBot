@echo off
setlocal
cd /d "%~dp0"

REM Experimental CPython JIT (3.13+) has hung this launcher after code edits.
REM Force it off before the interpreter starts.
set PYTHON_JIT=0
REM Avoid writing .pyc during frequent source edits (Defender can lock mid-import).
set PYTHONDONTWRITEBYTECODE=1
set PYTHONUNBUFFERED=1

REM Prefer a windowed interpreter so a blank console does not sit behind the UI.
REM Fall back to console python only if pythonw/pyw is unavailable.
where pyw >nul 2>&1
if %errorlevel%==0 (
  start "" pyw -3 launcher.py %*
  exit /b 0
)
where pythonw >nul 2>&1
if %errorlevel%==0 (
  start "" pythonw launcher.py %*
  exit /b 0
)
where py >nul 2>&1
if %errorlevel%==0 (
  echo pythonw/pyw not found — launching with a console window.
  py -3 launcher.py %*
  goto :eof
)
where python >nul 2>&1
if %errorlevel%==0 (
  echo pythonw/pyw not found — launching with a console window.
  python launcher.py %*
  goto :eof
)
echo Python 3 was not found. Install Python 3.10+ from python.org, then rerun this file.
pause
