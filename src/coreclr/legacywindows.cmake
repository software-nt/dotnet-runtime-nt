# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Opt-in native CoreCLR compatibility. Native AOT keeps its publish-time profiles.
set(CLR_CMAKE_LEGACY_WINDOWS "" CACHE STRING "Legacy Windows runtime baseline (win_95, win_nt4, win_nt5 or win_nt6)")
if(CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_95")
  include(${CMAKE_CURRENT_LIST_DIR}/win95.cmake)
  return()
endif()
if(CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt6")
  include(${CMAKE_CURRENT_LIST_DIR}/winnt6.cmake)
  return()
endif()

if(NOT CLR_CMAKE_LEGACY_WINDOWS STREQUAL "")
  if(NOT CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt4" AND NOT CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt5")
    message(FATAL_ERROR "Unknown CoreCLR legacy Windows profile")
  endif()
  if(NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
    message(FATAL_ERROR "CoreCLR legacy Windows currently requires Windows x86")
  endif()

  set(CLR_LEGACY_WINDOWS_MODULE WinNt5)
  set(CLR_LEGACY_WINDOWS_PREFIX winnt5)
  set(CLR_LEGACY_WINDOWS_BASELINE 5.0)
  if(CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt4")
    set(CLR_LEGACY_WINDOWS_MODULE WinNt4)
    set(CLR_LEGACY_WINDOWS_PREFIX winnt4)
    set(CLR_LEGACY_WINDOWS_BASELINE 4.0)
  endif()

  if(CLR_CMAKE_HOST_ARCH_I386)
    if(CLR_CMAKE_LEGACY_WINDOWS STREQUAL "win_nt4")
      add_definitions(-DTARGET_WINDOWS_NT4)
    else()
      add_definitions(-DTARGET_WINDOWS_NT5)
    endif()
    # LLD cannot consume MSVC /GL objects. Legacy NT also cannot install the UCRT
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
    set(_legacy_source "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/${CLR_LEGACY_WINDOWS_MODULE}Compat.c")
    set(_legacy_object "${CMAKE_CURRENT_BINARY_DIR}/${CLR_CMAKE_LEGACY_WINDOWS}_compat.obj")
    add_custom_command(OUTPUT "${_legacy_object}"
      COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" -c -O2 -march=i686 -mno-sse -mno-sse2
        -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1
        "${_legacy_source}" -o "${_legacy_object}"
      DEPENDS "${_legacy_source}"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/${CLR_LEGACY_WINDOWS_MODULE}Compat.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinNtConsole.inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinLegacyAnsi.inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration/WinLegacyConsoleOutput.inc"
      VERBATIM)
    add_custom_target(coreclr_${CLR_LEGACY_WINDOWS_PREFIX}_compat DEPENDS "${_legacy_object}")
    set(CLR_LEGACY_WINDOWS_OBJECT "${_legacy_object}")

    # Managed Random.Shared uses CNG's RNG even when no crypto API is requested.
    # This small, separately named facade supplies only that entry point on older NT.
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt.def" "EXPORTS\nBCryptGenRandom\n")
    add_library(${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt SHARED
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/${CLR_LEGACY_WINDOWS_MODULE}BCrypt.c"
      "${CMAKE_CURRENT_BINARY_DIR}/${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt.def"
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/LegacyFacade.rc")
    target_compile_definitions(${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt PRIVATE
      FX_VER_INTERNALNAME_STR=${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt.dll)
    target_link_libraries(${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt PRIVATE advapi32.lib kernel32.lib)
    target_link_options(${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt PRIVATE /NOENTRY /OSVERSION:${CLR_LEGACY_WINDOWS_BASELINE} /SUBSYSTEM:WINDOWS,${CLR_LEGACY_WINDOWS_BASELINE})
    install(TARGETS ${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt DESTINATION . COMPONENT runtime)

    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${CLR_LEGACY_WINDOWS_PREFIX}_ucrt.def"
      "EXPORTS\nmalloc=${CLR_LEGACY_WINDOWS_MODULE}Malloc\ncalloc=${CLR_LEGACY_WINDOWS_MODULE}Calloc\nrealloc=${CLR_LEGACY_WINDOWS_MODULE}Realloc\nfree=${CLR_LEGACY_WINDOWS_MODULE}Free\n_aligned_malloc=${CLR_LEGACY_WINDOWS_MODULE}AlignedMalloc\n_aligned_realloc=${CLR_LEGACY_WINDOWS_MODULE}AlignedRealloc\n_aligned_free=${CLR_LEGACY_WINDOWS_MODULE}AlignedFree\n")
    add_library(${CLR_LEGACY_WINDOWS_PREFIX}_ucrt SHARED
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/${CLR_LEGACY_WINDOWS_MODULE}Ucrt.c"
      "${CMAKE_CURRENT_BINARY_DIR}/${CLR_LEGACY_WINDOWS_PREFIX}_ucrt.def"
      "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows/LegacyFacade.rc")
    target_compile_definitions(${CLR_LEGACY_WINDOWS_PREFIX}_ucrt PRIVATE
      FX_VER_INTERNALNAME_STR=${CLR_LEGACY_WINDOWS_PREFIX}_ucrt.dll)
    target_link_libraries(${CLR_LEGACY_WINDOWS_PREFIX}_ucrt PRIVATE ${STATIC_MT_CRT_LIB} ${STATIC_MT_VCRT_LIB}
      kernel32.lib advapi32.lib ole32.lib oleaut32.lib user32.lib)
    install(TARGETS ${CLR_LEGACY_WINDOWS_PREFIX}_ucrt DESTINATION . COMPONENT runtime)
  endif()
endif()

function(target_legacy_windows target)
  if(CLR_LEGACY_WINDOWS_OBJECT)
    add_dependencies(${target} coreclr_${CLR_LEGACY_WINDOWS_PREFIX}_compat)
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
      add_dependencies(${target} ${CLR_LEGACY_WINDOWS_PREFIX}_bcrypt ${CLR_LEGACY_WINDOWS_PREFIX}_ucrt)
      # link.exe resolves these C++ data exports by their undecorated name.
      # LLD requires the aliases explicitly on the supported x86 configuration.
      target_link_options(${target} PRIVATE
        "/ALTERNATENAME:_g_CLREngineMetrics=?g_CLREngineMetrics@@3UtagCLR_ENGINE_METRICS@@A"
        "/ALTERNATENAME:_CLRJitAttachState=?CLRJitAttachState@@3KA")
    endif()
    # MSVC's linker has a 5.01 floor. LLD permits these earlier NT baselines.
    if(NOT target STREQUAL "singlefilehost")
      target_link_options(${target} PRIVATE /OSVERSION:${CLR_LEGACY_WINDOWS_BASELINE} /SUBSYSTEM:CONSOLE,${CLR_LEGACY_WINDOWS_BASELINE})
    endif()
  endif()
endfunction()
