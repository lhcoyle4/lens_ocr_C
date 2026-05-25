@echo off
echo Compiling OCR Helper using PowerShell and csc...
powershell -Command "$w = (Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\UnionMetadata' -Filter Windows.winmd -Recurse | Select-Object -First 1).FullName; if (-not $w) { Write-Error 'Windows.winmd not found'; exit 1 }; & C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe /noconfig /r:System.dll /r:System.Core.dll /r:C:\Windows\Microsoft.NET\Framework64\v4.0.30319\System.Runtime.dll /r:C:\Windows\Microsoft.NET\Framework64\v4.0.30319\System.Runtime.InteropServices.WindowsRuntime.dll /r:C:\Windows\Microsoft.NET\assembly\GAC_MSIL\System.Runtime.WindowsRuntime\v4.0_4.0.0.0__b77a5c561934e089\System.Runtime.WindowsRuntime.dll /r:$w /out:OcrHelper.exe OcrHelper.cs"
if %ERRORLEVEL% NEQ 0 (
    echo Compilation of OcrHelper FAILED!
    exit /b %ERRORLEVEL%
)

echo Compiling Lens OCR...
g++ -O3 -std=c++17 main.cpp -o LensOcr.exe -luser32 -lshell32 -lgdi32 -ladvapi32 -mwindows -static-libgcc -static-libstdc++ -static
if %ERRORLEVEL% NEQ 0 (
    echo Compilation of Lens OCR FAILED!
    exit /b %ERRORLEVEL%
)
echo Compilation successful! Generated OcrHelper.exe and LensOcr.exe
