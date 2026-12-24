# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Native library compatibility is separate from the CoreCLR and host profiles.
set(CLR_CMAKE_LEGACY_WINDOWS_LIBS "" CACHE STRING "Legacy native library baseline (win_nt4, win_nt5 or win_95)")
if(CLR_CMAKE_LEGACY_WINDOWS_LIBS STREQUAL "win_95")
  include(${CMAKE_CURRENT_LIST_DIR}/win95.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS_LIBS STREQUAL "win_nt4")
  include(${CMAKE_CURRENT_LIST_DIR}/winnt4.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS_LIBS STREQUAL "")
  return()
endif()
if(NOT CLR_CMAKE_LEGACY_WINDOWS_LIBS STREQUAL "win_nt5" OR NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
  message(FATAL_ERROR "Legacy native libraries currently require win_nt5 and Windows x86")
endif()

# Windows 2000 has no redistributable UCRT. Keep the static CRT and the same
# API fallbacks as CoreCLR. Other libraries from this build are not qualified.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
foreach(_kind EXE SHARED)
  string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
  string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
endforeach()
set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
set(_legacy_source "${CLR_SRC_NATIVE_DIR}/../coreclr/minipal/Windows/WinNt5Compat.c")
set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_nt5_libs_compat.obj")
add_custom_command(OUTPUT "${_legacy_object}"
  COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686 -mno-sse -mno-sse2
    -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1
    "${_legacy_source}" -o "${_legacy_object}"
  DEPENDS "${_legacy_source}"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNt5Compat.c"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNtConsole.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacyAnsi.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
  VERBATIM)
add_custom_target(native_libs_winnt5_compat DEPENDS "${_legacy_object}")

function(target_legacy_windows_library target)
  add_dependencies(${target} native_libs_winnt5_compat)
  set_source_files_properties("${_legacy_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(${target} PRIVATE "${_legacy_object}")
  target_link_libraries(${target} PRIVATE psapi.lib ws2_32.lib winmm.lib ntdll.lib ole32.lib version.lib advapi32.lib)
  target_link_options(${target} PRIVATE /OSVERSION:5.0 /SUBSYSTEM:WINDOWS,5.0)
endfunction()
