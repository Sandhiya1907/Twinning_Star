@echo off
cd /d "%~dp0"
echo Installing Smart Laundry dashboard dependencies...
npm install
if errorlevel 1 (
  echo.
  echo Installation failed. Check that Node.js is installed and internet is available.
  pause
  exit /b 1
)
echo.
echo Starting the dashboard...
npm run dev
pause
