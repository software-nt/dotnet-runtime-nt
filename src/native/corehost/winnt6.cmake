# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Windows 7 has dynamic static-TLS support. Native hosts can use the ordinary
# hostfxr path; no startup-import workers or pre-Vista host backend are needed.
if(NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
  message(FATAL_ERROR "Legacy NT6 native hosting currently requires Windows x86")
endif()

add_compile_definitions(TARGET_WINDOWS_NT6)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
foreach(_kind EXE SHARED)
  string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
  string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
endforeach()
set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
set(CLI_CMAKE_FALLBACK_OS win)
set(_legacy_source "${CLR_SRC_NATIVE_DIR}/../coreclr/minipal/Windows/WinNt6Compat.c")
set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_nt6_host_compat.obj")
add_custom_command(OUTPUT "${_legacy_object}"
  COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686
    -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00
    "${_legacy_source}" -o "${_legacy_object}"
  DEPENDS "${_legacy_source}"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNt6Compat.c"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacySystemCompat.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinNtConsole.inc"
    "${CLR_SRC_NATIVE_DIR}/../coreclr/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
  VERBATIM)
add_custom_target(corehost_winnt6_compat DEPENDS "${_legacy_object}")

function(target_legacy_windows_host target)
  add_dependencies(${target} corehost_winnt6_compat)
  set_source_files_properties("${_legacy_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(${target} PRIVATE "${_legacy_object}")
  target_link_libraries(${target} PRIVATE advapi32.lib user32.lib)
  target_link_options(${target} PRIVATE /OSVERSION:6.1 /SUBSYSTEM:CONSOLE,6.1)
endfunction()
