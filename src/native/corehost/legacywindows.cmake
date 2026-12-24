# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Separate opt-in from CoreCLR: runtime profiles do not select native hosts.
set(CLR_CMAKE_LEGACY_WINDOWS_HOST "" CACHE STRING "Legacy native host baseline (win_95, win_nt4, win_nt5 or win_nt6)")
if(CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_nt6")
  include(${CMAKE_CURRENT_LIST_DIR}/winnt6.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_95")
  include(${CMAKE_CURRENT_LIST_DIR}/win95.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_nt4")
  include(${CMAKE_CURRENT_LIST_DIR}/winnt4.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "")
  return()
endif()
if(NOT CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_nt5" OR NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
  message(FATAL_ERROR "Legacy native hosting currently requires win_nt5 and Windows x86")
endif()

add_compile_definitions(TARGET_WINDOWS_LEGACY_HOST)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
foreach(_kind EXE SHARED)
  # LLD does not accept the Source Link option added by configurecompiler.cmake.
  string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
  string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
endforeach()
set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
set(CLR_CMAKE_LEGACY_HOST_CORECLR "${CLR_ARTIFACTS_OBJ_DIR}/coreclr/windows.x86.${CMAKE_BUILD_TYPE}"
  CACHE PATH "Matching win_nt5 CoreCLR native object directory")
foreach(_library dlls/mscoree/coreclr/coreclr.lib jit/clrjit.lib winnt5_bcrypt.lib)
  if(NOT EXISTS "${CLR_CMAKE_LEGACY_HOST_CORECLR}/${_library}")
    message(FATAL_ERROR "Build win_nt5 CoreCLR first; missing ${CLR_CMAKE_LEGACY_HOST_CORECLR}/${_library}")
  endif()
endforeach()

set(CLI_CMAKE_FALLBACK_OS win)
set(_legacy_source "${CMAKE_CURRENT_SOURCE_DIR}/hostmisc/WinNt5Compat.c")
set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_nt5_host_compat.obj")
add_custom_command(OUTPUT "${_legacy_object}"
  COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686 -mno-sse -mno-sse2
    -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1
    "${_legacy_source}" -o "${_legacy_object}"
  DEPENDS "${_legacy_source}"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/minipal/Windows/WinNt5Compat.c"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNt5Compat.c"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNtConsole.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacyAnsi.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
  VERBATIM)
add_custom_target(corehost_winnt5_compat DEPENDS "${_legacy_object}")

function(target_legacy_windows_host target)
  if(NOT CLR_CMAKE_LEGACY_WINDOWS_HOST STREQUAL "win_nt5")
    return()
  endif()
  add_dependencies(${target} corehost_winnt5_compat)
  set_source_files_properties("${_legacy_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(${target} PRIVATE "${_legacy_object}")
  target_link_libraries(${target} PRIVATE psapi.lib ws2_32.lib winmm.lib ntdll.lib ole32.lib version.lib
    "${CLR_CMAKE_LEGACY_HOST_CORECLR}/winnt5_bcrypt.lib")
  target_link_options(${target} PRIVATE /NODEFAULTLIB:bcrypt.lib /OSVERSION:5.0 /SUBSYSTEM:CONSOLE,5.0)
  if(target STREQUAL "dotnet-fxr" OR target STREQUAL "dotnet-runtime")
    # Before Vista, the CRT and RapidJSON static TLS must exist at startup.
    target_link_libraries(${target} PRIVATE hostfxr)
    target_link_options(${target} PRIVATE /INCLUDE:_hostfxr_main_startupinfo /DEPENDENTLOADFLAG:0)
  endif()
  if(target STREQUAL "dotnet-runtime")
    # This worker starts in the normally resolved runtime directory, so its
    # startup imports establish CoreCLR/JIT/hostpolicy TLS for that version.
    # CoreLib's NT5 user/domain-name queries use Secur32. A startup import lets
    # the existing restricted loader reacquire the verified resident system DLL.
    # GetUserNameExW is NT5+, so future NT4/9x hosts must omit this import.
    target_link_libraries(${target} PRIVATE hostpolicy secur32.lib user32.lib
      "${CLR_CMAKE_LEGACY_HOST_CORECLR}/dlls/mscoree/coreclr/coreclr.lib"
      "${CLR_CMAKE_LEGACY_HOST_CORECLR}/jit/clrjit.lib")
    # Managed socket initialization also needs the System32-restricted loader
    # to reacquire Winsock. Keep it resident without starting Winsock here.
    # Process.CloseMainWindow uses User32 even for console-process cancellation.
    # Keep EnumWindows resident for the same restricted System32-only loader.
    target_link_options(${target} PRIVATE /INCLUDE:_coreclr_initialize@28 /INCLUDE:_getJit@0 /INCLUDE:_corehost_load /INCLUDE:_GetUserNameExW@12 /INCLUDE:_WSAStartup@8 /INCLUDE:_EnumWindows@8)
  endif()
endfunction()
