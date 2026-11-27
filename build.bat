@echo off
setlocal
if not exist bin mkdir bin
echo Building bin\CaroCraft.exe (C++17, Win32 + GDI+)...
g++ -O2 -std=c++17 -Wall -Wextra -Isrc ^
    src\main.cpp ^
    src\core\Renderer.cpp ^
    src\core\BitmapFont.cpp ^
    src\core\Sound.cpp ^
    src\game\ItemCatalog.cpp ^
    src\game\CaroLogic.cpp ^
    src\game\SaveManager.cpp ^
    src\ui\GameApp.cpp ^
    -o bin\CaroCraft.exe ^
    -static -mwindows -municode ^
    -lgdiplus -lgdi32 -luser32 -lwinmm

if %errorlevel% neq 0 (
    echo Build FAILED!
    exit /b %errorlevel%
)
echo Build SUCCEEDED: bin\CaroCraft.exe
endlocal
