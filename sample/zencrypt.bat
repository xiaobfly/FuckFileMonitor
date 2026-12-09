@echo off
setlocal

rem Folder with files to encrypt.
set "_enc_dir_=zencrypt"
rem Folder for the disguised images.
set "_done_dir_=done"
rem Folder with carrier images.
set "_pic_img_=pic"
rem Volume size in MB.
set "_file_size_=5"

if not "%~1"=="" set "_enc_dir_=%~1"
if not "%~2"=="" set "_done_dir_=%~2"
set "_build_dir_=%_done_dir_%.building"

if not exist "%_enc_dir_%" (
    echo Input folder not found: "%_enc_dir_%"
    exit /b 1
)
if not exist "%_pic_img_%" (
    echo Picture folder not found: "%_pic_img_%"
    exit /b 1
)

if exist "tmp" rmdir /S /Q "tmp"
mkdir "tmp" || goto :fail
if exist "%_build_dir_%" rmdir /S /Q "%_build_dir_%"
mkdir "%_build_dir_%" || goto :fail

.\7z.exe a -mx9 -md64m -mfb=273 -slp -ssw -v%_file_size_%m -p "tmp\tmp" "%_enc_dir_%"
if errorlevel 1 goto :fail

.\FuckFileMonitor.exe encrypt "%_pic_img_%" "tmp" "%_build_dir_%"
if errorlevel 1 goto :fail

if exist "%_done_dir_%" rmdir /S /Q "%_done_dir_%"
move /Y "%_build_dir_%" "%_done_dir_%" >nul || goto :fail

echo Done. Encrypted images are in "%_done_dir_%".
exit /b 0

:fail
echo Encryption failed. The previous "%_done_dir_%" was not changed.
if exist "%_build_dir_%" rmdir /S /Q "%_build_dir_%"
pause
exit /b 1
