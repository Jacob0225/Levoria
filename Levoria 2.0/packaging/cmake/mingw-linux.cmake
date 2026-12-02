# Cross-build on Linux. Set LEVORIA_MINGW_ROOT to a relocatable MinGW prefix
# (containing bin/x86_64-w64-mingw32-g++), and LEVORIA_WINDOWS_PREFIX to
# the installation prefix of the Windows dependencies.
foreach(name LEVORIA_MINGW_ROOT LEVORIA_WINDOWS_PREFIX LEVORIA_WINDOWS_QT)
    set(${name} "$ENV{${name}}" CACHE PATH "Levoria cross-build dependency path")
endforeach()
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER "${LEVORIA_MINGW_ROOT}/bin/x86_64-w64-mingw32-gcc")
set(CMAKE_CXX_COMPILER "${LEVORIA_MINGW_ROOT}/bin/x86_64-w64-mingw32-g++")
set(CMAKE_RC_COMPILER "${LEVORIA_MINGW_ROOT}/bin/x86_64-w64-mingw32-windres")
set(CMAKE_FIND_ROOT_PATH "${LEVORIA_MINGW_ROOT}/x86_64-w64-mingw32" "${LEVORIA_WINDOWS_PREFIX}" "${LEVORIA_WINDOWS_QT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
