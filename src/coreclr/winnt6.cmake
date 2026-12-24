# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Windows 7 is the NT6 baseline. Vista users can use the NT5 profile instead.
if(NOT CLR_CMAKE_TARGET_WIN32 OR NOT (CLR_CMAKE_TARGET_ARCH_I386 OR CLR_CMAKE_TARGET_ARCH_AMD64))
  message(FATAL_ERROR "CoreCLR win_nt6 requires Windows x86 or x64")
endif()

if(CLR_CMAKE_HOST_ARCH_I386 OR CLR_CMAKE_HOST_ARCH_AMD64)
  add_definitions(-DTARGET_WINDOWS_NT6)
  # Keep the CRT static even in Release; Windows 7 does not ship the UCRT.
  foreach(_kind EXE SHARED)
    string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
    string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  endforeach()
  if(CLR_CMAKE_HOST_ARCH_I386)
    set(_legacy_gcc "i686-w64-mingw32-gcc.exe")
    set(_legacy_arch "i686")
  else()
    set(_legacy_gcc "x86_64-w64-mingw32-gcc.exe")
    set(_legacy_arch "x86-64")
  endif()
  set(CLR_CMAKE_LEGACY_WINDOWS_GCC "${_legacy_gcc}" CACHE FILEPATH "Legacy compatibility C compiler")
  set(_legacy_source "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/WinNt6Compat.c")
  set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_nt6_compat.obj")
  add_custom_command(OUTPUT "${_legacy_object}"
    COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=${_legacy_arch}
      -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00
      "${_legacy_source}" -o "${_legacy_object}"
    DEPENDS "${_legacy_source}"
      "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinNt6Compat.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinLegacySystemCompat.inc"
      "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinNtConsole.inc"
      "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
    VERBATIM)
  add_custom_target(coreclr_winnt6_compat DEPENDS "${_legacy_object}")
  set(CLR_LEGACY_WINDOWS_OBJECT "${_legacy_object}")

  # Share the seven allocation wrappers; this is not a full UCRT replacement.
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/winnt6_ucrt.def"
    "EXPORTS\nmalloc=WinNt5Malloc\ncalloc=WinNt5Calloc\nrealloc=WinNt5Realloc\nfree=WinNt5Free\n_aligned_malloc=WinNt5AlignedMalloc\n_aligned_realloc=WinNt5AlignedRealloc\n_aligned_free=WinNt5AlignedFree\n")
  add_library(winnt6_ucrt SHARED
    "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/WinNt5Ucrt.c"
    "${CMAKE_CURRENT_BINARY_DIR}/winnt6_ucrt.def"
    "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/LegacyFacade.rc")
  target_compile_definitions(winnt6_ucrt PRIVATE FX_VER_INTERNALNAME_STR=winnt6_ucrt.dll)
  target_link_libraries(winnt6_ucrt PRIVATE ${STATIC_MT_CRT_LIB} ${STATIC_MT_VCRT_LIB}
    kernel32.lib advapi32.lib user32.lib)
  install(TARGETS winnt6_ucrt DESTINATION . COMPONENT runtime)
endif()

function(target_legacy_windows target)
  if(CLR_LEGACY_WINDOWS_OBJECT)
    add_dependencies(${target} coreclr_winnt6_compat)
    set_source_files_properties("${CLR_LEGACY_WINDOWS_OBJECT}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(${target} PRIVATE "${CLR_LEGACY_WINDOWS_OBJECT}")
    target_link_libraries(${target} PRIVATE advapi32.lib user32.lib)
    if(target STREQUAL "coreclr")
      add_dependencies(${target} winnt6_ucrt)
    endif()
    if(NOT target STREQUAL "singlefilehost")
      target_link_options(${target} PRIVATE /OSVERSION:6.1 /SUBSYSTEM:CONSOLE,6.1)
    endif()
  endif()
endfunction()
