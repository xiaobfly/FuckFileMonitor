@echo off
setlocal

rem Folder with disguised images to decrypt.
set "_in_dir_=incoming"
rem Workspace for recovered volumes.
set "_tmp_dir_=tmp"
rem Folder for extracted files.
set "_dec_dir_=zdecrypt"
rem Carrier folder required by the exe argument list; decrypt does not read it.
set "_pic_img_=pic"

if not exist "%_in_dir_%" (
    mkdir "%_in_dir_%"
    echo Put the disguised images in "%_in_dir_%" and run again.
    exit /b 1
)
if not exist "%_pic_img_%" (
    echo Picture folder not found: "%_pic_img_%"
    exit /b 1
)

if exist "%_tmp_dir_%" rmdir /S /Q "%_tmp_dir_%"
mkdir "%_tmp_dir_%" || goto :fail
if not exist "%_dec_dir_%" mkdir "%_dec_dir_%" || goto :fail

.\FuckFileMonitor.exe decrypt "%_pic_img_%" "%_in_dir_%" "%_tmp_dir_%"
if errorlevel 1 goto :fail

.\7z.exe x -aou -p -o"%_dec_dir_%" "%_tmp_dir_%\*.7z.*"
if errorlevel 1 goto :fail

echo Done. Decrypted files are in "%_dec_dir_%".
exit /b 0

:fail
echo Decryption failed.
if exist "%_tmp_dir_%" rmdir /S /Q "%_tmp_dir_%"
pause
exit /b 1
