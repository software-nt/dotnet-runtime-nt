# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Windows 95 CoreCLR compatibility. Default and NT profiles stay unchanged.
if(NOT CLR_CMAKE_TARGET_WIN32 OR NOT CLR_CMAKE_TARGET_ARCH_I386)
  message(FATAL_ERROR "Windows 95 CoreCLR requires Windows x86")
endif()
set(CLR_LEGACY_WINDOWS_MODULE Win95)
set(CLR_LEGACY_WINDOWS_PREFIX win95)
set(CLR_LEGACY_WINDOWS_BASELINE 4.0)
if(CLR_CMAKE_HOST_ARCH_I386)
  add_definitions(-DTARGET_WINDOWS_95)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
  foreach(_kind EXE SHARED)
    # LLD does not accept the Source Link option added by configurecompiler.cmake.
    string(REPLACE " /sourcelink:${CLR_SOURCELINK_FILE_PATH}" "" CMAKE_${_kind}_LINKER_FLAGS "${CMAKE_${_kind}_LINKER_FLAGS}")
    string(REPLACE "/NODEFAULTLIB:libucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
    string(REPLACE "/DEFAULTLIB:ucrt.lib" "" CMAKE_${_kind}_LINKER_FLAGS_RELEASE "${CMAKE_${_kind}_LINKER_FLAGS_RELEASE}")
  endforeach()
  set(CLR_CMAKE_LEGACY_WINDOWS_GCC "i686-w64-mingw32-gcc.exe" CACHE FILEPATH "Legacy compatibility C compiler")
  set(CLR_CMAKE_LEGACY_WINDOWS_LINKER "lld-link.exe" CACHE FILEPATH "Legacy PE linker")
  set(CLR_CMAKE_WIN95_SOFTFLOAT "" CACHE PATH "SoftFloat 3e source and integer-only Win32-SSE2-MinGW build")
  find_program(CLR_CMAKE_WIN95_ASSEMBLER llvm-mc.exe REQUIRED)
  set(CLR_LEGACY_WINDOWS_HOST_LINKER "${CMAKE_LINKER}")
  set(CMAKE_LINKER "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}")
  set(_pal "${CMAKE_CURRENT_SOURCE_DIR}/minipal/Windows")
  set(_aot "${CMAKE_CURRENT_SOURCE_DIR}/nativeaot/BuildIntegration")
  set(_gcc_options -c -O2 -march=i686 -mno-sse -mno-sse2 -ffreestanding -fno-stack-protector -D_WIN32_WINNT=0x0A00 -DPSAPI_VERSION=1)
  configure_file("${_pal}/Win95Exports.rsp.in" "${CMAKE_CURRENT_BINARY_DIR}/win95_exports.rsp" COPYONLY)
  set(CLR_LEGACY_WINDOWS_OBJECT "${CMAKE_CURRENT_BINARY_DIR}/win_95_compat.obj")
  add_custom_command(OUTPUT "${CLR_LEGACY_WINDOWS_OBJECT}"
    COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" ${_gcc_options} "${_pal}/Win95Compat.c" -o "${CLR_LEGACY_WINDOWS_OBJECT}"
    DEPENDS "${_pal}/Win95Compat.c" "${_pal}/Win95Fault.inc" "${_aot}/Win9xCompat.c" "${_aot}/Win95Compat.inc"
      "${_aot}/WinLegacyAnsi.inc" "${_aot}/WinLegacyConsoleOutput.inc"
    VERBATIM)
  add_custom_target(coreclr_win95_compat DEPENDS "${CLR_LEGACY_WINDOWS_OBJECT}")
  foreach(_asm Startup DllStartup Thread Cxx Guard)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Win95${_asm}.obj"
      COMMAND "${CLR_CMAKE_WIN95_ASSEMBLER}" --triple=i686-pc-windows-msvc --filetype=obj
        "${_pal}/Win95${_asm}.s" -o "${CMAKE_CURRENT_BINARY_DIR}/Win95${_asm}.obj"
      DEPENDS "${_pal}/Win95${_asm}.s" VERBATIM)
  endforeach()
  find_program(CLR_CMAKE_WIN95_PYTHON python.exe REQUIRED)
  get_filename_component(_llvm_tools "${CLR_CMAKE_WIN95_ASSEMBLER}" DIRECTORY)
  file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" _vc_tools)
  set(_crt_archive "${_vc_tools}/lib/x86/libvcruntime.lib")
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj"
    COMMAND "${CLR_CMAKE_WIN95_PYTHON}" "${_pal}/Win95Cxx.py"
      "${_crt_archive}" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj" "${_llvm_tools}"
    DEPENDS "${_pal}/Win95Cxx.py" "${_crt_archive}" VERBATIM)
  add_custom_target(coreclr_win95_cxx DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/Win95Cxx.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.def"
    "EXPORTS\nWin95Initialize\nWin95ExceptionHandler\nWin95CreateThread\nWin95TryEmulate\nWin95CopyXmmState\n")
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Win95Xmm.obj"
    COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_GCC}" ${_gcc_options}
      "-I${CLR_CMAKE_WIN95_SOFTFLOAT}/source/include" "${_pal}/Win95Xmm.c" -o "${CMAKE_CURRENT_BINARY_DIR}/Win95Xmm.obj"
    DEPENDS "${_pal}/Win95Xmm.c" "${_pal}/Win95LoadConfig.inc" "${_aot}/Win95Xmm.c" VERBATIM)
  # Keep the custom freestanding link, but use the ordinary RC compiler and
  # generated runtime version headers required by shared-framework packaging.
  add_library(win95_xmm_version OBJECT "${_pal}/LegacyFacade.rc")
  target_compile_definitions(win95_xmm_version PRIVATE FX_VER_INTERNALNAME_STR=win95_xmm.dll)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.dll" "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.lib"
    COMMAND "${CLR_CMAKE_LEGACY_WINDOWS_LINKER}" /DLL /ENTRY:Win95XmmDllEntry@12 /MACHINE:X86 /OSVERSION:4.0 /SUBSYSTEM:WINDOWS,4.0
      "/OUT:${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.dll" "/IMPLIB:${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.lib"
      "/DEF:${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.def" "${CMAKE_CURRENT_BINARY_DIR}/Win95Xmm.obj"
      "${CMAKE_CURRENT_BINARY_DIR}/Win95Thread.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95Guard.obj" "${CLR_CMAKE_WIN95_SOFTFLOAT}/build/Win32-SSE2-MinGW/softfloat.a" kernel32.lib
      $<TARGET_OBJECTS:win95_xmm_version>
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/Win95Xmm.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95Thread.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95Guard.obj"
      win95_xmm_version $<TARGET_OBJECTS:win95_xmm_version>
    VERBATIM)
  add_custom_target(coreclr_win95_xmm DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.dll" "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.lib")
  add_custom_target(coreclr_win95_startup DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/Win95Startup.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95DllStartup.obj")

  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/win95_bcrypt.def" "EXPORTS\nBCryptGenRandom\n")
  add_library(win95_bcrypt SHARED "${_pal}/Win95BCrypt.c" "${CMAKE_CURRENT_BINARY_DIR}/win95_bcrypt.def" "${_pal}/LegacyFacade.rc")
  target_compile_definitions(win95_bcrypt PRIVATE FX_VER_INTERNALNAME_STR=win95_bcrypt.dll)
  target_link_libraries(win95_bcrypt PRIVATE advapi32.lib kernel32.lib)
  target_link_options(win95_bcrypt PRIVATE /NOENTRY /OSVERSION:4.0 /SUBSYSTEM:WINDOWS,4.0)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/win95_ucrt.def"
    "EXPORTS\nmalloc=Win95Malloc\ncalloc=Win95Calloc\nrealloc=Win95Realloc\nfree=Win95Free\n_aligned_malloc=Win95AlignedMalloc\n_aligned_realloc=Win95AlignedRealloc\n_aligned_free=Win95AlignedFree\n")
  add_library(win95_ucrt SHARED "${_pal}/Win95Ucrt.c" "${CMAKE_CURRENT_BINARY_DIR}/win95_ucrt.def" "${_pal}/LegacyFacade.rc")
  target_compile_definitions(win95_ucrt PRIVATE FX_VER_INTERNALNAME_STR=win95_ucrt.dll)
  target_link_libraries(win95_ucrt PRIVATE ${STATIC_MT_CRT_LIB} ${STATIC_MT_VCRT_LIB} kernel32.lib advapi32.lib ole32.lib oleaut32.lib user32.lib)
  install(TARGETS win95_bcrypt win95_ucrt DESTINATION . COMPONENT runtime)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.dll" DESTINATION . COMPONENT runtime)
endif()

function(target_legacy_windows target)
  if(CLR_LEGACY_WINDOWS_OBJECT)
    add_dependencies(${target} coreclr_win95_compat coreclr_win95_xmm coreclr_win95_startup coreclr_win95_cxx)
    set_source_files_properties("${CLR_LEGACY_WINDOWS_OBJECT}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(${target} PRIVATE "${CLR_LEGACY_WINDOWS_OBJECT}")
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Win95Cxx.obj" "${CMAKE_CURRENT_BINARY_DIR}/Win95RealCxx.obj")
    target_link_libraries(${target} PRIVATE psapi.lib ws2_32.lib winmm.lib ole32.lib version.lib
      "${CMAKE_CURRENT_BINARY_DIR}/win95_xmm.lib")
    if(target STREQUAL "corerun")
      target_link_libraries(${target} PRIVATE "$<TARGET_LINKER_FILE:coreclr>" "$<TARGET_LINKER_FILE:clrjit>")
      add_dependencies(${target} coreclr clrjit)
      target_link_options(${target} PRIVATE /INCLUDE:_coreclr_initialize@28 /INCLUDE:_getJit@0 /DEPENDENTLOADFLAG:0 /ENTRY:Win95ExeStartup)
      target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Win95Startup.obj")
    elseif(NOT target STREQUAL "singlefilehost")
      target_link_options(${target} PRIVATE /ENTRY:Win95DllStartup@12)
      target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Win95DllStartup.obj")
    endif()
    if(target STREQUAL "coreclr")
      add_dependencies(${target} win95_bcrypt win95_ucrt)
      target_link_options(${target} PRIVATE
        "/ALTERNATENAME:_g_CLREngineMetrics=?g_CLREngineMetrics@@3UtagCLR_ENGINE_METRICS@@A"
        "/ALTERNATENAME:_CLRJitAttachState=?CLRJitAttachState@@3KA"
        "@${CMAKE_CURRENT_BINARY_DIR}/win95_exports.rsp")
    endif()
    if(NOT target STREQUAL "singlefilehost")
      target_link_options(${target} PRIVATE /OSVERSION:4.0 /SUBSYSTEM:CONSOLE,4.0)
    endif()
  endif()
endfunction()
