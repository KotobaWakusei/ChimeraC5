@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel%==0 (
  set "PY=py -3"
) else (
  set "PY=python"
)
echo [1/2] Installing PyInstaller...
%PY% -m pip install --upgrade pyinstaller
if errorlevel 1 goto :fail
echo [2/2] Building ChimeraC5-Control.exe ...
%PY% -m PyInstaller --noconfirm --clean --onefile --windowed --name "ChimeraC5-Control" chimera_ctl.py
if errorlevel 1 goto :fail
echo.
echo Done: %~dp0dist\ChimeraC5-Control.exe
pause
exit /b 0
:fail
echo Build failed.
pause
exit /b 1
