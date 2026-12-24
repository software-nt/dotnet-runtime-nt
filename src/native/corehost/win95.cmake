# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

if(NOT CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_95" OR NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
  message(FATAL_ERROR "Windows 95/98 native hosting requires win_95 and Windows x86")
endif()

add_compile_definitions(TARGET_WINDOWS_LEGACY_HOST TARGET_WINDOWS_WIN95_HOST)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
foreach(_kind EXE SHARED)
  string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
  string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
endforeach()
set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
set(CLR_CMAKE_LEGACY_HOST_CORECLR "${CLR_ARTIFACTS_OBJ_DIR}/coreclr/windows.x86.${CMAKE_BUILD_TYPE}"
  CACHE PATH "Matching win_95 CoreCLR native import directory")
foreach(_library dlls/mscoree/coreclr/coreclr.lib jit/clrjit.lib win95_bcrypt.lib win95_xmm.lib)
  if(NOT EXISTS "${CLR_CMAKE_LEGACY_HOST_CORECLR}/${_library}")
    message(FATAL_ERROR "Build win_95 CoreCLR first; missing ${CLR_CMAKE_LEGACY_HOST_CORECLR}/${_library}")
  endif()
endforeach()

set(CLI_CMAKE_FALLBACK_OS win)
set(_pal "${CLR_SRC_NATIVE_DIR}/../coreclr/minipal/Windows")
set(_aot "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration")
set(_legacy_source "${CMAKE_CURRENT_SOURCE_DIR}/hostmisc/Win95Compat.c")
set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_95_host_compat.obj")
add_custom_command(OUTPUT "${_legacy_object}"
  COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686 -mno-sse -mno-sse2
    -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1
    "${_legacy_source}" -o "${_legacy_object}"
  DEPENDS "${_legacy_source}" "${_pal}/Win95Compat.c" "${_pal}/Win95Fault.inc"
    "${_aot}/Win9xCompat.c" "${_aot}/Win95Compat.inc" "${_aot}/Win95Thread.h"
    "${_aot}/WinLegacyAnsi.inc" "${_aot}/WinLegacyConsoleOutput.inc"
  VERBATIM)

find_program(CLR_CMAKE_WIN95_ASSEMBLER llvm-mc.exe REQUIRED)
get_filename_component(_llvm_tools "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}" DIRECTORY)
foreach(_asm Startup DllStartup Cxx)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Win95${_asm}.obj"
    COMMAND "${CLR_CMAKE_WIN95_ASSEMBLER}" --triple=i686-pc-windows-msvc --filetype=obj
      "${_pal}/Win95${_asm}.s" -o "${CMAKE_CURRENT_BINARY_DIR}/Win95${_asm}.obj"
    DEPENDS "${_pal}/Win95${_asm}.s" VERBATIM)
endforeach()
find_program(CLR_CMAKE_WIN95_PYTHON python.exe REQUIRED)
file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" _vc_tools)
set(_crt_archive "${_vc_tools}/lib/x86/libvcruntime.lib")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj"
  COMMAND "${CLR_CMAKE_WIN95_PYTHON}" "${_pal}/Win95Cxx.py"
    "${_crt_archive}" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj" "${_llvm_tools}"
  DEPENDS "${_pal}/Win95Cxx.py" "${_crt_archive}" VERBATIM)
add_custom_target(corehost_win95_compat DEPENDS "${_legacy_object}"
  "${CMAKE_CURRENT_BINARY_DIR}/Win95Startup.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95DllStartup.obj"
  "${CMAKE_CURRENT_BINARY_DIR}/Win95Cxx.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj")

function(target_legacy_windows_host target)
  if(NOT CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_95")
    return()
  endif()
  add_dependencies(${target} corehost_win95_compat)
  set_source_files_properties("${_legacy_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(${target} PRIVATE "${_legacy_object}"
    "${CMAKE_CURRENT_BINARY_DIR}/Win95Cxx.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj")
  target_link_libraries(${target} PRIVATE psapi.lib ws2_32.lib winmm.lib ole32.lib version.lib
    "${CLR_CMAKE_LEGACY_HOST_CORECLR}/win95_bcrypt.lib"
    "${CLR_CMAKE_LEGACY_HOST_CORECLR}/win95_xmm.lib")
  # Keep startup dependencies in trusted layout/system directories. DLLs must
  # resolve their adjacent helper when loaded by a stock modern apphost, which
  # does not carry the Win9x helper in its own application directory.
  set(_dependent_load_flags 0xA00)
  if(target STREQUAL "hostfxr" OR target STREQUAL "hostpolicy")
    set(_dependent_load_flags 0x900)
  endif()
  target_link_options(${target} PRIVATE /NODEFAULTLIB:bcrypt.lib /OSVERSION:4.0 /SUBSYSTEM:CONSOLE,4.0
    /DEPENDENTLOADFLAG:${_dependent_load_flags})
  if(target STREQUAL "hostfxr" OR target STREQUAL "hostpolicy")
    # Win9x does not deliver the static CRT TLS callbacks during DLL attach.
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Win95DllStartup.obj")
    target_link_options(${target} PRIVATE /ENTRY:Win95DllStartup@12)
  else()
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Win95Startup.obj")
    target_link_options(${target} PRIVATE /ENTRY:Win95ExeStartup)
  endif()
  if(target STREQUAL "dotnet-fxr" OR target STREQUAL "dotnet-runtime")
    target_link_libraries(${target} PRIVATE hostfxr)
    target_link_options(${target} PRIVATE /INCLUDE:_hostfxr_main_startupinfo /DEPENDENTLOADFLAG:0)
  endif()
  if(target STREQUAL "dotnet-runtime")
    # Preload the selected CLR/JIT/hostpolicy, without an NT-only Secur32 import.
    target_link_libraries(${target} PRIVATE hostpolicy user32.lib
      "${CLR_CMAKE_LEGACY_HOST_CORECLR}/dlls/mscoree/coreclr/coreclr.lib"
      "${CLR_CMAKE_LEGACY_HOST_CORECLR}/jit/clrjit.lib")
    target_link_options(${target} PRIVATE /INCLUDE:_coreclr_initialize@28 /INCLUDE:_getJit@0
      /INCLUDE:_corehost_load /INCLUDE:_WSAStartup@8 /INCLUDE:_EnumWindows@8)
  endif()
endfunction()
