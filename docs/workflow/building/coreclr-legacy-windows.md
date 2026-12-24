# Experimental CoreCLR on legacy Windows

The opt-in CoreCLR profiles run x86 managed IL on Windows NT 4 SP6 (`win_nt4`)
and Windows 2000 SP4 (`win_nt5`), and x86 or x64 managed IL on Windows 7 or later
(`win_nt6`). They extend the Native AOT work through a separate build path.
Current `main` builds .NET 12. All three NT profiles also run on Windows 11.
The NT4 and NT5 CoreCLR profiles remain x86-only. The separate x86 Windows 95
prototype is described below.

This is a runtime foundation, not a complete SDK distribution. The supported
entry point is the source-built `corerun.exe`, with the matching runtime and
framework assemblies beside it. A separate experimental NT5
[native-host profile](corehost-legacy-windows.md) also supplies `dotnet.exe`,
hostfxr and hostpolicy for an app-local runtime bundle. The standard SDK layout,
MSBuild and SDK installation/packaging remain future work.

## NT4/NT5 build

Build on a supported Windows host with the normal runtime prerequisites,
an i686 MinGW GCC compiler, and LLD's PE linker. GCC compiles the compatibility
C object; MSVC builds CoreCLR and the JIT. The profile uses LLD because MSVC's
linker cannot emit the required NT 4.0/5.0 subsystem minimum. Diagnostic helper
DLLs retain the MSVC linker and are not qualified for legacy deployment.

For a complete Release build, put `i686-w64-mingw32-gcc.exe` and `lld-link.exe`
on `PATH` and pass the profile through the normal build driver:

```powershell
.\build.cmd -subset clr+libs+host -arch x86 -rc Release -lc Release /m:6 /nr:false /p:NoPgoOptimize=true /p:NativeOptimizationDataSupported=false /p:CMakeArgs=-DCLR_CMAKE_LEGACY_WINDOWS=win_nt5
```

Replace `win_nt5` with `win_nt4` for NT 4 SP6. Both profiles support the same
build-driver option and have separate compatibility C sources and facades.

The profile disables MSVC link-time code generation, which LLD cannot consume,
and keeps the CRT linked statically. The usual Release UCRT dependency cannot be
installed on Windows 2000. Host/debugging helper outputs from the full build are
build artifacts, not a qualified legacy SDK.

For a Checked runtime, the following two-step path was also tested. First
produce the usual x86 build, including the managed framework:

```powershell
.\build.cmd -subset clr+libs+host -arch x86 -rc Checked -lc Release /m:6 /nr:false /p:NoPgoOptimize=true /p:NativeOptimizationDataSupported=false
```

In an x86 MSVC developer environment, configure the existing native object
directory and build the three runtime entry points. Set the compiler/linker
variables to the actual tool paths installed on the build host:

```powershell
$obj = 'artifacts/obj/coreclr/windows.x86.Checked'
cmake -S src/coreclr -B $obj -DCLR_CMAKE_LEGACY_WINDOWS=win_nt5 "-DCLR_CMAKE_LEGACY_WINDOWS_GCC=$gcc" "-DCLR_CMAKE_LEGACY_WINDOWS_LINKER=$lldLink"
cmake --build $obj --target coreclr clrjit corerun --parallel 6
```

The option is cached. Configure with `-DCLR_CMAKE_LEGACY_WINDOWS=` and rebuild
when returning that object directory to a normal Windows build. Separate
checkouts/object directories avoid mixing deployment artifacts.

Stage the framework DLLs from `artifacts/bin/runtime/net12.0-windows-Release-x86`
and the matching `System.Private.CoreLib.dll`. For Release, take the five native
files below and CoreLib from `artifacts/bin/coreclr/windows.x86.Release`.
For the two-step Checked build, take CoreLib from
`artifacts/bin/coreclr/windows.x86.Checked` and replace the native binaries with
these outputs from its object directory:

- `hosts/corerun/corerun.exe`
- `dlls/mscoree/coreclr/coreclr.dll`
- `jit/clrjit.dll`
- `winnt5_bcrypt.dll` and `winnt5_ucrt.dll` for `win_nt5`
- `winnt4_bcrypt.dll` and `winnt4_ucrt.dll` for `win_nt4`

Stage only the matching profile's native files. Switching a cached build directory
can leave older files with the other profile's names in its output directory.

Keep application DLLs and their dependencies in the same staging directory, then
run from there:

```powershell
.\corerun.exe -p System.Globalization.Invariant=true -p System.Runtime.UseLegacyWindowsClock=true -p System.Diagnostics.Tracing.EventSource.IsSupported=false app.dll
```

The initial qualification disables the diagnostic IPC server with
`DOTNET_EnableDiagnostics=0`. Invariant globalization and the legacy clock switch
are required for this baseline. EventSource may be disabled to avoid its handled
ETW registration errors on Windows 2000. This does not supply ETW support.

## Runtime adaptations

The profile binds native compatibility functions and also resolves a scoped set
of managed P/Invokes through those functions. Application DLLs with similarly
named exports are not substituted. Known missing library contracts have explicit
fallbacks; unknown DLLs and entry points retain normal failure behavior.

`corerun` imports both CoreCLR and the JIT at process startup. Their native static
TLS cannot be initialized by ordinary `LoadLibrary` on pre-Vista Windows.
Embedding hosts need the same startup-loading arrangement; arbitrary dynamic
hosting is not supported. See Microsoft's
[static TLS restrictions](https://learn.microsoft.com/en-us/cpp/parallel/thread-local-storage-tls).

NT 4 and Windows 2000 have no vectored exception handlers. The x86 CLR frame handler invokes
the managed-fault dispatch path instead. Native unhandled-exception filters are
not used as a replacement for first-chance dispatch. The context capture includes
x86 integer, control, segment and floating-point/SSE state. Stack handling uses
the existing path without `SetThreadStackGuarantee` when that API is absent.

NT 4 and Windows 2000 use a TLS/DLL thread-detach fallback where native FLS is absent.
Foreign-thread callback tests pass with concurrent GC and DLL loading. This
fallback still runs under loader lock, unlike modern FLS. Those tests are not a
proof against every loader/GC interaction; mixed-mode DLLs, fibers and embedding
hosts need further qualification.

Assembly stream loading uses the old executable-mapping semantics only on NT 4/NT 5.0
x86. Newer Windows keeps its explicit execute flags. The newer file-mapping flags
were introduced after Windows 2000; see Microsoft's
[memory protection constants](https://learn.microsoft.com/en-us/windows/win32/memory/memory-protection-constants).

The synchronization fallbacks favor functional behavior over performance.
Processor topology falls back to one group/node. The runtime still requires its
normal x86 instruction baseline, including SSE2; the profile does not add support
for early x86 CPUs. Compatibility code also uses `cmpxchg8b` and `fxsave`.

## NT 4 differences

The NT 4 adapter adds the older file-size, seek, memory-status and write-watch
behavior to the common runtime adaptations. Managed `RtlGetVersion` calls use
the same native fallback as runtime calls. Memory write-watch is unavailable;
the GC uses its existing path without it.

NT 4 has no native timer queues or thread-pool timers. The only CoreCLR native
consumer of `CreateThreadpoolTimer` is the optional delayed MulticoreJit profile
writer, which tolerates failure to create that timer. Delayed background profile
writes are omitted on NT 4. Managed `Timer`, tasks and the portable pool pass the
focused tests independently of this optional native facility.

COM+ object contexts are unavailable on NT 4. The adapter returns explicit COM
failure for the missing context APIs and does not claim full COM hosting support.
The missing security-descriptor control operation also fails explicitly; it does
not silently weaken an ACL. Diagnostic IPC remains outside qualification.

## Facades and limits

`winnt4_bcrypt.dll` and `winnt5_bcrypt.dll` each supply only `BCryptGenRandom` with the system-preferred RNG
flag, backed by the existing Windows CryptoAPI provider. This is enough for
`Random.Shared` and random-byte requests. It does not implement CNG hashing,
encryption, certificates or TLS. Roslyn's command-line source reader currently
fails because `BCryptOpenAlgorithmProvider` is unavailable; that is a separate
SDK prerequisite, not a successful compiler qualification.

`winnt4_ucrt.dll` and `winnt5_ucrt.dll` each supply the seven allocation exports used by `NativeMemory`
and the portable thread pool, using the statically linked CRT. It is not a full
Universal CRT replacement. Allocation and freeing must use the matching facade.
Neither facade requires OS installation or a compatibility extension.

The qualification covers JIT and Reflection.Emit, managed and foreign threads,
GC/finalizers, exceptions, collectible assembly loading, selected common APIs and
Fisl. It does not establish full BCL conformance. Native diagnostic/debugger tools,
standalone GC DLLs, instruction-level GC stress requiring CoreDisTools, and the
full SDK remain outside the current qualification. Existing Native AOT profiles
keep their normal build path and their own documented support scope.

The NT 4 profile has been exercised in Checked and Release on Windows NT 4 SP6
x86 and Windows 11. The NT 5 profile has the same original qualification, plus a
Checked regression run after adding NT 4, on Windows 2000 SP4 and Windows 11: nine focused runtime groups, 36 selected
API smoke groups, Fisl CLI/console REPL, and three selected groups under
allocation/transition GC stress. Qualification receipts, build/source identities
and diagnostic failures are retained in the research folder; this is not a claim
that every .NET API works on Windows 2000.

## NT6: Windows 7 and later

Select `-DCLR_CMAKE_LEGACY_WINDOWS=win_nt6` for a Windows 7 baseline. Both x86
and x64 are supported. Windows 7 is the priority; this profile deliberately sets
the PE minimum to NT 6.1 and does not target Vista. The NT5 profile remains the
alternative for systems older than Windows 7.

Use MSVC and an architecture-matching MinGW GCC compiler on the build host.
The compatibility object is compiled with GCC, while the normal MSVC linker and
optimization path are retained. NT6 does not require LLD or the NT5 profile's
forced disabling of link-time code generation. For example, with
`x86_64-w64-mingw32-gcc.exe` on `PATH`:

```powershell
.\build.cmd -subset clr+libs+host -arch x64 -rc Release -lc Release /m:6 /nr:false /p:NoPgoOptimize=true /p:NativeOptimizationDataSupported=false /p:CMakeArgs=-DCLR_CMAKE_LEGACY_WINDOWS=win_nt6
```

For x86, use `-arch x86` and `i686-w64-mingw32-gcc.exe`. The CMake cache option
`CLR_CMAKE_LEGACY_WINDOWS_GCC` can select an explicit compiler path. Use separate
object directories for different architectures and keep each staged runtime's
architecture, configuration, CoreLib and framework assemblies together.

Stage the matching framework assemblies and CoreLib as described above, with
these four native files from the corresponding CoreCLR object directory:

- `hosts/corerun/corerun.exe`
- `dlls/mscoree/coreclr/coreclr.dll`
- `jit/clrjit.dll`
- `winnt6_ucrt.dll`

The NT6 profile uses Windows 7's native FLS, vectored exception handling,
context capture, synchronization, thread pool, processor topology and ETW
registration/writes. CoreCLR and the JIT load normally; pre-Vista startup import
and TLS workarounds are not enabled. The shared AOT NT6 adapter supplies console
translation and optional post-Windows-7 APIs, including condition-variable-based
address waits. Newer Windows forwards address waits to its native implementation.
Application exports and unknown native libraries/entry points retain normal
resolution behavior.

On x64, the growable unwind-table APIs are resolved dynamically. Windows 7
retains the per-heap function-table callbacks that CoreCLR already registers;
Windows 8 and later retain native growable-table publication. OS unwind lookup
and exception handling through JIT code are tested. Windows 7 kernel ETW stack
sampling of JIT code is not supplied by the callback fallback.

The CRT remains static. `winnt6_ucrt.dll` reuses the NT5 allocation wrappers for
the seven managed allocation exports when a system UCRT is absent; it is not a
general UCRT implementation. Availability of the DLL-search security update does
not imply availability of the UCRT, so those checks are independent. Windows 7
provides native BCrypt; the NT5 RNG facade is not deployed with this profile.

Run with invariant globalization, without the NT5 clock or EventSource switches:

```powershell
.\corerun.exe -p System.Globalization.Invariant=true app.dll
```

Qualification disables diagnostic IPC with `DOTNET_EnableDiagnostics=0`.
Native ETW entry points and managed EventSource are tested independently; this
does not qualify the native debugger/profiler tools or diagnostic IPC server.

The explicit `System.Threading.ThreadPool.UseWindowsThreadPool=true` setting
passes in Release on Windows 7, but x64 Checked hit an intermittent ReadyToRun
fixup assertion there (`ceeload.cpp`, `*fixupCell != 0`). That combination remains
unqualified. The default portable thread pool passes in both configurations;
leave this optional setting at its default for Windows 7 x64 Checked. No
assertion or ReadyToRun validation is suppressed by the profile.
The full SDK, hostfxr/hostpolicy and SDK installation remain outside this port.

An optional Roslyn compilation probe still fails on Windows 7 during source
checksumming (CS1504 / `0xc100000d`). The current framework hashing provider
requests `BCRYPT_HASH_REUSABLE_FLAG`, which Windows 7 does not support. A native
probe confirms ordinary hash-handle creation succeeds while the reusable flag
is rejected. This remains a framework/SDK prerequisite; native BCrypt presence
does not establish compatibility of every managed cryptography API.

The available Windows 7 guest is SP1 x64, supporting both native x64 and x86
WOW64 testing. Windows 7 RTM and Vista are not qualified by those results.
The adapters retain optional XState and DLL-search fallbacks for installations
without the corresponding Windows 7 updates.

## Windows 95 prototype

The separate x86 `win_95` CoreCLR profile uses MSVC for the runtime/JIT, i686 GCC
for the compatibility/CPU-emulation objects, and LLVM's assembler and PE linker.
It reuses the Native AOT software-SSE decoder and an integer-only SoftFloat 3e
archive. It does not install an OS compatibility layer. Current main is .NET 12.

Start with the normal x86 Release build and matching managed framework described
above. In an x86 MSVC developer environment, configure the native object directory
with `-DCLR_CMAKE_LEGACY_WINDOWS=win_95` and
`-DCLR_CMAKE_WIN95_SOFTFLOAT=C:/path/to/SoftFloat-3e`. The latter directory must
contain the already-built integer-only archive at
`build/Win32-SSE2-MinGW/softfloat.a`, as used by the Native AOT Win95 profile.
`i686-w64-mingw32-gcc.exe`, `lld-link.exe`, `llvm-mc.exe`, `llvm-ar.exe`,
`llvm-objcopy.exe`, `llvm-nm.exe`, and Python must be available. The selected MSVC
CRT must provide the tested x86 CxxFrameHandler3 ABI; the build script extracts
and renames its object in the build tree without modifying the installed CRT.

Build `coreclr`, `clrjit`, and `corerun`. Take native files from the object tree,
including `win95_xmm.dll`, `win95_ucrt.dll`, and `win95_bcrypt.dll`, and stage them
beside matching CoreLib/framework/app assemblies. Incremental native CMake builds
do not refresh the installed bin copies. Retain the invariant-globalization,
legacy-clock and diagnostics settings used for NT, plus these tested properties:

```text
System.Diagnostics.Tracing.EventSource.IsSupported=false
System.IO.UseWin32DirectoryEnumeration=true
System.Runtime.InteropServices.UseExplicitGCHandleChecks=true
System.Diagnostics.Process.UseToolhelpSnapshot=true
```

On actual Win95 the profile uses CoreCLR's validated managed PE mapper and
single executable mappings. Its native DLL boundary delivers missing PE TLS
thread callbacks, so C++ thread-local state is initialized and removed before
DLL teardown. Software-SSE operand faults are returned to managed exception
handling at the original PC; unrecognized fault addresses remain access
violations. Modern Windows retains native mapping, COM and TLS callback behavior.

This remains an experimental runtime foundation. Release builds pass the focused
CoreCLR/API/Fisl qualification on stock Windows 95 OSR2.1 and Windows 11. Checked
Win95 builds and Windows 98 need their own tests. Software SSE makes startup much
slower than on NT; validation children need more than a five-second deadline and
must receive the same legacy runtime properties as their parent. Default
managed threads work without COM initialization where MTA is unavailable; explicit
MTA and built-in COM interop are unavailable there. The profile does not implement
NT stack-guard restoration, general cryptography, globalization, asynchronous
native I/O, mixed-mode hosting, arbitrary dynamic loading of CoreCLR/JIT, fibers,
or the SDK/debugger/tooling distribution. Only system RNG is supplied by its
BCrypt facade. The software-SSE decoder covers selected instruction forms, not a
complete CPU emulator. Keep the CPU baseline and these limits in application
compatibility claims.

For source state, native fixtures, guest receipts and qualification boundaries,
see `research/dotnet/coreclr-win95-20261219` in the surrounding workspace.
