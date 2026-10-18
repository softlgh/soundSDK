@echo off
rem _idf.bat — 在 git-bash 下调用 ESP-IDF 命令的包装脚本
rem 用法: _idf.bat idf.py build
rem        _idf.bat idf.py add-dependency "espressif/esp-dl"
rem 必须先删 MSYSTEM (idf_tools.py 检测到该变量存在即报错, 空值也不行)

set "MSYSTEM="
set "IDF_TOOLS_PATH=F:\c_soft\Espressif"
call F:\c_soft\Espressif\frameworks\esp-idf-v5.3.5\export.bat >nul 2>&1
F:\c_soft\Espressif\python_env\idf5.3_py3.11_env\Scripts\python.exe %IDF_PATH%\tools\idf.py %*
