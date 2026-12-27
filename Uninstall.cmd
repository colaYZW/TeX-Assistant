@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
pushd "%~dp0" || exit /b 1
set "PY="
py -3 -I -B -c "import sys, tkinter; sys.exit(sys.version_info < (3,11))" >nul 2>&1
if not errorlevel 1 set "PY=py -3"
if not defined PY (
  python -I -B -c "import sys, tkinter; sys.exit(sys.version_info < (3,11))" >nul 2>&1
  if not errorlevel 1 set "PY=python"
)
if not defined PY (
  echo Please install Python 3.11+ with Tcl/Tk from https://www.python.org/downloads/windows/
  echo 请先安装 Python 3.11 或更高版本并保留 Tcl/Tk 组件。
  popd
  pause
  exit /b 1
)
%PY% -I -B -X utf8 install.py --gui --uninstall
set "STATUS=%ERRORLEVEL%"
popd
if not "%STATUS%"=="0" pause
exit /b %STATUS%
