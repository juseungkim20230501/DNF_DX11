@echo off
REM Engine 빌드 결과를 Client가 쓰는 위치로 복사한다. (Engine 빌드 후 이벤트에서 자동 실행)
REM 인자 = 구성 이름 (Debug / Release). 구성마다 lib·dll을 따로 둔다
cd /d "%~dp0"

set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Debug

REM 명령어   옵션    원본 위치                                 복사 위치

xcopy /y/s/q    .\Engine\Public\*.*                       .\EngineSDK\inc\              || exit /b 1
xcopy /y/q/i    .\Engine\Bin\%CONFIG%\*.lib               .\EngineSDK\lib\%CONFIG%\     || exit /b 1
xcopy /y/q/i    .\Engine\Bin\%CONFIG%\*.dll               .\Client\Bin\%CONFIG%\        || exit /b 1
REM 외부 라이브러리 dll (FMOD)
xcopy /y/q/i    .\Engine\ThirdPartyLib\*.dll             .\Client\Bin\%CONFIG%\        || exit /b 1

exit /b 0
