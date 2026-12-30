@echo off
setlocal
cd /d "%~dp0.."
where cl >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Visual Studio Developer Command Prompt.
  exit /b 1
)
if not exist .pio\native-tests mkdir .pio\native-tests
cl /nologo /std:c++17 /EHsc /W4 /DCJSON_HIDE_SYMBOLS /D_CRT_SECURE_NO_WARNINGS /I.pio\libdeps\seeed_xiao_esp32c3\Arduino_JSON\src test\native_regressions.cpp .pio\libdeps\seeed_xiao_esp32c3\Arduino_JSON\src\cjson\cJSON.c /Fo.pio\native-tests\ /Fe.pio\native-tests\regressions.exe
if errorlevel 1 exit /b 1
.pio\native-tests\regressions.exe
exit /b %errorlevel%
