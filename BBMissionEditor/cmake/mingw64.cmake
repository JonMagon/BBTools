set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

# Supply the target Qt/dependency SDK using CMAKE_PREFIX_PATH. Host tools
# (moc/rcc) remain native executables, selected through QT_HOST_PATH.
set(CMAKE_FIND_ROOT_PATH
    ${CMAKE_PREFIX_PATH}
    "/usr/x86_64-w64-mingw32/sys-root/mingw"
)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
