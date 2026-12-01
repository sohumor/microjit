# Local Windows development toolchain: standalone LLVM clang-cl + lld.
# Requires the Windows 10/11 SDK (for headers, libs and rc.exe).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64 CACHE STRING "" FORCE)
set(LLVM_ROOT "C:/Program Files/LLVM" CACHE PATH "Standalone LLVM installation")

set(CMAKE_C_COMPILER "${LLVM_ROOT}/bin/clang-cl.exe" CACHE FILEPATH "" FORCE)
set(CMAKE_CXX_COMPILER "${LLVM_ROOT}/bin/clang-cl.exe" CACHE FILEPATH "" FORCE)
set(CMAKE_AR "${LLVM_ROOT}/bin/llvm-lib.exe" CACHE FILEPATH "" FORCE)
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(CMAKE_C_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_CXX_FLAGS_INIT "-fuse-ld=lld")

file(GLOB microjit_sdk_versions LIST_DIRECTORIES true
    "C:/Program Files (x86)/Windows Kits/10/bin/10.*")
list(SORT microjit_sdk_versions COMPARE NATURAL ORDER DESCENDING)
foreach(microjit_sdk_version IN LISTS microjit_sdk_versions)
    if(EXISTS "${microjit_sdk_version}/x64/rc.exe")
        set(CMAKE_RC_COMPILER "${microjit_sdk_version}/x64/rc.exe" CACHE FILEPATH "" FORCE)
        break()
    endif()
endforeach()