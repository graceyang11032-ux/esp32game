@echo off
setlocal EnableExtensions
pushd "%~dp0"

set "ROOT=%~dp0"
set "CLI=%ROOT%tools\arduino-cli.exe"
set "SKETCH=%ROOT%PixelPlatformer"
set "FQBN=esp32:esp32:nodemcu-32s"
set "ESP32_INDEX=https://espressif.github.io/arduino-esp32/package_esp32_index.json"
set "TFT_FLAGS=-DUSER_SETUP_LOADED -DVSPI_HOST=SPI3_HOST -DST7796_DRIVER -DTFT_WIDTH=320 -DTFT_HEIGHT=480 -DTFT_MISO=19 -DTFT_MOSI=23 -DTFT_SCLK=18 -DTFT_CS=14 -DTFT_DC=21 -DTFT_RST=22 -DSPI_FREQUENCY=27000000 -DSPI_READ_FREQUENCY=16000000 -DLOAD_GLCD -DLOAD_FONT2 -DLOAD_FONT4"

if not exist "%CLI%" (
  echo Arduino CLI is missing. Downloading the official Windows x64 release...
  powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\install-arduino-cli.ps1"
  if errorlevel 1 goto :fail
)

if not exist "%SKETCH%\PixelPlatformer.ino" (
  echo Sketch not found: "%SKETCH%\PixelPlatformer.ino"
  goto :fail
)

"%CLI%" core list | findstr /I /C:"esp32:esp32" >nul
if errorlevel 1 (
  echo Installing the Espressif ESP32 board core. The first install may take several minutes.
  "%CLI%" config add board_manager.additional_urls "%ESP32_INDEX%"
  "%CLI%" core update-index
  if errorlevel 1 goto :fail
  "%CLI%" core install esp32:esp32
  if errorlevel 1 goto :fail
)

call :ensurelib "TFT_eSPI"
if errorlevel 1 goto :fail
call :ensurelib "Adafruit GFX Library"
if errorlevel 1 goto :fail
call :ensurelib "Adafruit SSD1306"
if errorlevel 1 goto :fail

set "PORT=%~1"
if not defined PORT (
  for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\detect-port.ps1"`) do set "PORT=%%P"
)

if not defined PORT (
  echo No ESP32 USB serial port was detected.
  set /p "PORT=Connect the board, then enter its COM port (for example COM4). Press Enter to compile only: "
)

if not defined PORT (
  echo Compiling only because no COM port was supplied.
  "%CLI%" compile --fqbn "%FQBN%" --build-path "%ROOT%build-platformer" --export-binaries --build-property "compiler.cpp.extra_flags=%TFT_FLAGS%" "%SKETCH%"
  if errorlevel 1 goto :fail
  echo Compile succeeded. Connect the ESP32 and run flash-platformer.bat COMx to upload.
  goto :success
)

echo Compiling and uploading to %PORT% ...
"%CLI%" compile --fqbn "%FQBN%" --port "%PORT%" --upload --verify --build-path "%ROOT%build-platformer" --export-binaries --build-property "compiler.cpp.extra_flags=%TFT_FLAGS%" "%SKETCH%"
if errorlevel 1 goto :uploadfail
echo Upload and verification succeeded on %PORT%.
goto :success

:ensurelib
"%CLI%" lib list | findstr /I /C:"%~1" >nul
if errorlevel 1 (
  echo Installing library: %~1
  "%CLI%" lib install "%~1"
  if errorlevel 1 exit /b 1
)
exit /b 0

:success
popd
pause
exit /b 0

:uploadfail
echo.
echo ESP32 upload failed. If the message says "Wrong boot mode", hold BOOT and tap EN or RESET.
echo Keep BOOT held, then press any key here to retry. Release BOOT after esptool starts connecting.
pause >nul
echo Retrying upload to %PORT% ...
"%CLI%" compile --fqbn "%FQBN%" --port "%PORT%" --upload --verify --build-path "%ROOT%build-platformer" --export-binaries --build-property "compiler.cpp.extra_flags=%TFT_FLAGS%" "%SKETCH%"
if errorlevel 1 goto :fail
echo Upload and verification succeeded on %PORT%.
goto :success

:fail
echo.
echo Build or upload failed. Review the error above and see README.md.
popd
pause
exit /b 1



