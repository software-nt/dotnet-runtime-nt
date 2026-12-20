# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Opt-in native CoreCLR compatibility. Native AOT keeps its publish-time profiles.
set(CLR_CMAKE_LEGACY_WINDOWS "" CACHE STRING "Legacy Windows runtime baseline (win_nt5 or win_nt6)")
if(CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt6")
  include(${CMAKE_CURRENT_LIST_DIR}/winnt6.cmake)
  return()
endif()
if(NOT CLR_CMAKE_LEGACY_WINDOWS STREQUAL "")
  if(NOT CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt5")
    message(FATAL_ERROR "Unknown CoreCLR legacy Windows profile")
  endif()
  if(NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
    message(FATAL_ERROR "CoreCLR win_nt5 currently requires Windows x86")
  endif()

  if(CLR_CMAKE_HOST_ARCH_I386)
    add_definitions(-DTARGET_WINDOWS_NT5)
    # LLD cannot consume MSVC /GL objects. NT 5.0 also cannot install the UCRT
    # update assumed by the ordinary Release configuration, so retain static CRT.
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
    foreach(_kind EXE SHARED)
      # LLD does not accept the Source Link option added by configurecompiler.cmake.
      string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
      string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
      string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
    endforeach()
    set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
    set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
    set(CLR_LEGACY_WINDOWS_HOST_LINKER "${CMAKE_LINKER}")
    set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
    set(_legacy_source "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/WinNt5Compat.c")
    set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/win_nt5_compat.obj")
    add_custom_command(OUTPUT "${_legacy_object}"
      COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686 -mno-sse -mno-sse2
        -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1
        "${_legacy_source}" -o "${_legacy_object}"
      DEPENDS "${_legacy_source}"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinNt5Compat.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinNtConsole.inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
      VERBATIM)
    add_custom_target(coreclr_winnt5_compat DEPENDS "${_legacy_object}")
    set(CLR_LEGACY_WINDOWS_OBJECT "${_legacy_object}")

    # Managed Random.Shared uses CNG's RNG even when no crypto API is requested.
    # This small, separately named facade supplies only that entry point on NT 5.0.
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/winnt5_bcrypt.def" "EXPORTS\nBCryptGenRandom\n")
    add_library(winnt5_bcrypt SHARED
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/WinNt5BCrypt.c"
      "${CMAKE_CURRENT_BINARY_DIR}/winnt5_bcrypt.def")
    target_link_libraries(winnt5_bcrypt PRIVATE advapi32.lib kernel32.lib)
    target_link_options(winnt5_bcrypt PRIVATE /NOENTRY /OSVERSION:5.0 /SUBSYSTEM:WINDOWS,5.0)
    install(TARGETS winnt5_bcrypt DESTINATION . COMPONENT runtime)

    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/winnt5_ucrt.def"
      "EXPORTS\nmalloc=WinNt5Malloc\ncalloc=WinNt5Calloc\nrealloc=WinNt5Realloc\nfree=WinNt5Free\n_aligned_malloc=WinNt5AlignedMalloc\n_aligned_realloc=WinNt5AlignedRealloc\n_aligned_free=WinNt5AlignedFree\n")
    add_library(winnt5_ucrt SHARED
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/WinNt5Ucrt.c"
      "${CMAKE_CURRENT_BINARY_DIR}/winnt5_ucrt.def")
    target_link_libraries(winnt5_ucrt PRIVATE ${STATIC_MT_CRT_LIB} ${STATIC_MT_VCRT_LIB}
      kernel32.lib advapi32.lib ole32.lib oleaut32.lib user32.lib)
    install(TARGETS winnt5_ucrt DESTINATION . COMPONENT runtime)
  endif()
endif()

function(target_legacy_windows target)
  if(CLR_LEGACY_WINDOWS_OBJECT)
    add_dependencies(${target} coreclr_winnt5_compat)
    set_source_files_properties("${CLR_LEGACY_WINDOWS_OBJECT}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(${target} PRIVATE "${CLR_LEGACY_WINDOWS_OBJECT}")
    target_link_libraries(${target} PRIVATE psapi.lib ws2_32.lib winmm.lib ntdll.lib ole32.lib version.lib)
    if(target STREQUAL "corerun")
      # Before Vista, native static TLS requires loading DLLs at process startup.
      # Both CoreCLR and the JIT contain static TLS. Import one entry point each.
      target_link_libraries(${target} PRIVATE "$<TARGET_LINKER_FILE:coreclr>" "$<TARGET_LINKER_FILE:clrjit>")
      add_dependencies(${target} coreclr clrjit)
      target_link_options(${target} PRIVATE /INCLUDE:_coreclr_initialize@28 /INCLUDE:_getJit@0)
      # The default SYSTEM32-only import search excludes the adjacent runtime DLLs.
      target_link_options(${target} PRIVATE /DEPENDENTLOADFLAG:0)
    elseif(target STREQUAL "coreclr")
      add_dependencies(${target} winnt5_bcrypt winnt5_ucrt)
      # link.exe resolves these C++ data exports by their undecorated name.
      # LLD requires the aliases explicitly on the supported x86 configuration.
      target_link_options(${target} PRIVATE
        "/ALTERNATENAME:_g_CLREngineMetrics=?g_CLREngineMetrics@@3UtagCLR_ENGINE_METRICS@@A"
        "/ALTERNATENAME:_CLRJitAttachState=?CLRJitAttachState@@3KA")
    endif()
    # MSVC's linker has a 5.01 floor. LLD permits the actual NT 5.0 baseline.
    if(NOT target STREQUAL "singlefilehost")
      target_link_options(${target} PRIVATE /OSVERSION:5.0 /SUBSYSTEM:CONSOLE,5.0)
    endif()
  endif()
endfunction()
