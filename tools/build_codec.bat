@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
cl /nologo /O2 /EHsc /LD /w /std:c++17 /Iooz /FIsys/types.h /FIsys/stat.h codec_dll.cpp ooz\kraken.cpp ooz\bitknit.cpp ooz\lzna.cpp texcodec\src\bc7.cpp /Fe:dnf_codec.dll /Fo:ooz_obj\ 
