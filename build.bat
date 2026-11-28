@echo off
rem build script: load MSVC env, compile src, link libs into build\bin\backrooms.exe
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build\bin mkdir build\bin
if exist build\bin\backrooms.exe del build\bin\backrooms.exe
cl /nologo /utf-8 /EHsc /O2 /MD /I include src\*.cpp src\*.c /link /OUT:build\bin\backrooms.exe libs\glfw3.lib opengl32.lib gdi32.lib user32.lib shell32.lib
if not exist build\bin\backrooms.exe (
    echo BUILD FAILED
    exit /b 1
)
echo BUILD OK
