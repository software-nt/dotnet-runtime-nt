# Experimental native hosts on legacy Windows NT

The opt-in `CLR_CMAKE_LEGACY_WINDOWS_HOST=win_nt5` profile builds x86
`dotnet.exe`, `hostfxr.dll`, `hostpolicy.dll`, and two native worker executables
for Windows 2000 SP4. Both app-local bundles and versioned host/shared-runtime
layouts run managed applications, the focused CoreCLR probe and Fisl on
Windows 2000 and Windows 11. Current `main` builds .NET 12.

The independent `CLR_CMAKE_LEGACY_WINDOWS_HOST=win_nt4` profile builds the same
native products for Windows NT 4 SP6. It uses its own C adapter and CMake settings,
PE 4.0 headers and the NT4 CoreCLR facades, and omits the NT5-only Secur32 startup
import. Both profiles use the shared startup-TLS worker protocol below Vista, and the
ordinary in-process path on newer kernels. Native NT4 host
qualification and the separate SDK startup investigation are recorded in
`research/dotnet/sdk-nt4-host/README.md`. The managed producer options below also support NT4 SDK composition and
matching private runtime-pack packaging.

The ordinary SDK/global.json and framework resolvers select the versions. An
IL-only SDK built from `dotnet/sdk`, combined with the opt-in MSBuild changes,
can create C# and Visual Basic projects, restore offline dependencies, compile
through the shared compiler server, run framework-dependent apphosts, publish a
console application, and pack and consume an unsigned local NuGet package on
Windows 2000. Three-project parallel builds also pass. This is an experimental
SDK subset, not complete SDK support. Online restore and trust, workloads,
embedding APIs, COM/ijw hosts, debugger tools and installers remain unqualified. The [CoreCLR guide](coreclr-legacy-windows.md) describes the
runtime prerequisite.

## Build

Use an x86 MSVC developer environment, i686 MinGW GCC and LLD. First produce
the matching `win_nt5` CoreCLR and managed framework, plus the ordinary native
host build prerequisites. For example, from the repository root:

```powershell
.\build.cmd -subset clr+libs+host -arch x86 -c Release -rc Release -lc Release /m:6 /nr:false /p:NoPgoOptimize=true /p:NativeOptimizationDataSupported=false /p:CMakeArgs=-DCLR_CMAKE_LEGACY_WINDOWS=win_nt5
```

Then opt the existing native host object directory into the separate host
profile. Keep the compiler, architecture and Release configuration consistent:

```powershell
$obj = 'artifacts/obj/win-x86.Release/corehost'
$clr = (Resolve-Path 'artifacts/obj/coreclr/windows.x86.Release').Path
cmake -S src/native/corehost -B $obj -DCLR_CMAKE_LEGACY_WINDOWS_HOST=win_nt5 "-DCLR_CMAKE_LEGACY_HOST_CORECLR=$clr"
cmake --build $obj --target dotnet dotnet-fxr dotnet-runtime hostfxr hostpolicy apphost --parallel 6
```

For NT4, select `win_nt4` for both the CoreCLR and native-host CMake options.
Supply the matching NT4 CoreCLR import libraries/facades; do not mix native runtime
profiles. NT4 native hosting is x86 only. Keep separate object directories when
building more than one profile.

For Windows 7, `CLR_CMAKE_LEGACY_WINDOWS_HOST=win_nt6` builds the x86 muxer,
apphost, hostfxr and hostpolicy with PE 6.1 headers and the existing NT6 adapters.
Build targets `dotnet hostfxr hostpolicy apphost`; this profile uses ordinary
dynamic static-TLS support and has no startup-import worker executables. Its
matching runtime uses system CNG and `winnt6_ucrt.dll`, whose standard version
resource is required by the runtime-pack producer. SDK application bundles may
select this independently of the SDK tool host. A source-published NT6
self-contained application passes eight API modes on Windows 7 with matching
apphost, hostfxr, hostpolicy and runtime. The NT6 clock adapter resolves precise
time dynamically and falls back on Windows 7. This is application-pack
qualification, not a complete NT6 SDK tool-host qualification.

`CLR_CMAKE_LEGACY_WINDOWS_GCC` and `CLR_CMAKE_LEGACY_WINDOWS_LINKER` can select
explicit GCC and LLD paths. The host profile retains a static CRT and disables
MSVC link-time optimization. CoreCLR's existing seven-allocation facade and
RNG facade remain app-local. No OS compatibility layer is installed.

The host option is separate from `CLR_CMAKE_LEGACY_WINDOWS`; existing NT4,
NT5, NT6 and 9x runtime builds do not acquire native-host changes implicitly.
Other host products from the build tree are not qualified for old Windows.
The options are cached; use a separate object directory for normal hosts, or
clear `CLR_CMAKE_LEGACY_WINDOWS_HOST` and rebuild when switching back.

### Native compression library

The separate `CLR_CMAKE_LEGACY_WINDOWS_LIBS=win_nt5` option (or `win_nt4` for NT4) builds the x86
`System.IO.Compression.Native.dll` needed by templates and NuGet archives. It
reuses the selected profile's compatibility object, static CRT and legacy linker configuration.
Only this native library is qualified by the option; other library outputs from
the tree are not automatically compatible. For an already configured native
library object directory:

```powershell
$libs = 'artifacts/obj/native/net12.0-windows-Release-x86'
cmake -S src/native/libs -B $libs -DCLR_CMAKE_LEGACY_WINDOWS_LIBS=win_nt5
cmake --build $libs --target System.IO.Compression.Native --parallel 6
```

Stage the DLL beside the managed framework and include its native asset in the
framework's `.deps.json`. Verify that it has no static TLS directory before
loading it dynamically on pre-Vista systems. The qualified DLL has PE OS and
subsystem versions 5.0 and no dynamic UCRT dependency. Clear the cached option
and rebuild, or use a different object directory, for ordinary library builds.

## Runtime packs for self-contained applications

The explicit MSBuild packaging option `LegacyWindowsHost=win_nt5` adds the
startup-TLS workers and NT5 RNG/allocation facade DLLs to the CoreCLR runtime
pack. It currently requires Windows x86 and rejects missing native inputs.
Build matching native products first: this packaging option does not select
CMake profiles or make ordinary Microsoft native binaries compatible. Select
those artifact directories through the existing `DotNetHostBinDir`,
`CoreCLRArtifactsPath` and libraries artifact-path build properties when using
isolated builds. The facade CMake targets include the standard native version
resources required by runtime-pack validation.

`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-SELF-CONTAINED.md` records real
runtime-pack production, source restore/publish and SDK-independent application
execution on Windows 2000 and Windows 11. No runtime files are injected after
publish. The app verifies its CoreLib/native module paths with shared-runtime
root variables pointing at a nonexistent directory; Unicode child arguments,
redirected output, native allocation and exit-code forwarding also pass. The
actual guest-built deployment runs after copying it outside the SDK tree on
Windows 11. A full option-off package build retains the original runtime
payload; the NT5 option adds exactly four native assets.

This checkpoint uses a private locally produced `12.0.0-dev` runtime pack and
the already ported bindable apphost in the private SDK. The SDK follow-up in
`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-SINGLE-FILE-INTEGRATED.md` also
supports self-contained managed bundles with the native runtime files beside the
executable. Compression, native bootstrap extraction and a physically one-file
host remain separate embedded-host work. Native R2R publishing, self-contained
ASP.NET/Desktop apps and optional native Windows-PDB reading remain unqualified. The latter package asset still has a
Vista PE baseline.

The pre-Vista NT FileVersionInfo path now falls back to a bounded PE resource
reader when a long or extended path fails the native version-size query. The
Windows library adds the existing System.Reflection.Metadata and
System.Collections.Immutable framework dependencies. Modern Windows and the
legacy ANSI path retain their native queries. The reader handles standard PE
version resources, not NE resources or complete MUI language selection. It queries
validated raw resource blocks in managed code: raw PE bytes do not satisfy
[VerQueryValue's opaque-buffer contract](https://devblogs.microsoft.com/oldnewthing/20061226-06/?p=28603).
Only buffers returned by the native version API use the native query path.
`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-FILE-VERSION.md` records 17
passing FileVersionInfo tests on both Windows 2000 and Windows 11, fresh source
publishes with byte-identical dependency manifests and all 191 runtime assets
matching the new package. Other legacy systems and Native AOT size effects
have not been qualified in this follow-up.
The later `research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-SINGLE-FILE.md` checkpoint
records the raw-query correction and framework-dependent SDK bundle qualification.

The optional source-built ILLink package now carries the same opt-in NT5 tool
runtime profile and is composed unchanged into the SDK's offline `library-packs`
feed. `research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-TRIMMING.md` records automatic
restore/selection, actual unused-type removal, and plain/bundled trimmed app
execution on Windows 2000 and Windows 11. This does not qualify arbitrary
reflection-heavy applications as trim-safe or expand the native workload scope.

## App-local layout

Take these five files from the host object tree, not older installed copies:

- `dotnet/dotnet.exe`
- `dotnet/dotnet-fxr.exe`
- `dotnet/dotnet-runtime.exe`
- `fxr/standalone/hostfxr.dll`
- `hostpolicy/standalone/hostpolicy.dll`

Put all five beside the matching `win_nt5` `coreclr.dll`, `clrjit.dll`,
`winnt5_bcrypt.dll`, `winnt5_ucrt.dll`, CoreLib, framework assemblies and the
application assemblies. An adjacent `hostfxr.dll` retains the app-local bundle
behavior. Otherwise the muxer uses the normal `host/fxr/<version>` selection.

An app-local application's runtime configuration can contain the following
properties, without requesting a shared framework:

```json
{
  "runtimeOptions": {
    "configProperties": {
      "System.Globalization.Invariant": true,
      "System.Runtime.UseLegacyWindowsClock": true,
      "System.Diagnostics.Tracing.EventSource.IsSupported": false
    }
  }
}
```

Use the normal application `.deps.json` when available and stage its complete
dependencies. The focused fixtures use the host's fallback assembly scan for a
flat deployment without a `.deps.json`; that is not SDK dependency resolution.
The historical focused fixtures set `DOTNET_EnableDiagnostics=0`. Current
Win9x-profile CoreCLR skips its unsupported debugger controller by default on
actual Win9x; it preserves explicit overrides and normal initialization on NT.
Diagnostic-client attachment is still unqualified. `dotnet --info` and
`dotnet app.dll` use the ported native host chain.
`--info` reporting no installed SDKs or shared runtimes is expected in this layout.

## Versioned layout

Stage the native files as follows. Each version directory must have a valid
semantic version, and app runtime configurations must request the corresponding
shared framework normally.

```text
dotnet.exe
host/fxr/<host-version>/hostfxr.dll
host/fxr/<host-version>/dotnet-fxr.exe
host/fxr/<host-version>/dotnet-runtime.exe
shared/Microsoft.NETCore.App/<runtime-version>/hostpolicy.dll
shared/Microsoft.NETCore.App/<runtime-version>/coreclr.dll
shared/Microsoft.NETCore.App/<runtime-version>/clrjit.dll
shared/Microsoft.NETCore.App/<runtime-version>/winnt5_bcrypt.dll
shared/Microsoft.NETCore.App/<runtime-version>/winnt5_ucrt.dll
shared/Microsoft.NETCore.App/<runtime-version>/<managed framework files and manifests>
sdk/<sdk-version>/<IL-only SDK payload>
```

The `apphost/standalone/apphost.exe` output is a bindable x86 template. Stage it
in the matching `Microsoft.NETCore.App.Host.win-x86` pack and use the normal
`Microsoft.NET.HostModel.AppHost.HostWriter` API to bind SDK tool apphosts. The
fixture binds `MSBuild.exe`, `csc.exe`, `vbc.exe` and `VBCSCompiler.exe`.
Both C# and Visual Basic compilation have been exercised. App-relative root
bindings must point to the root muxer directory, not the runtime worker. The template resolves
hostfxr normally, then delegates through the same TLS workers with the original
application path and arguments. Self-contained console apphosts are qualified
with the separately produced NT5 runtime pack described below. Single-file
publishing remains unqualified.

The runtime's `.deps.json` must describe both its managed assemblies and native
CoreCLR/JIT assets. Keep application fixtures out of that manifest: a framework
entry can take precedence over an application assembly of the same name.
The hostfxr component's `PublishToDisk` target now accepts
`LegacyWindowsHost=win_nt5` and copies both workers beside hostfxr in the normal
versioned output directory. It requires Windows x86 and matching existing native
inputs, rejecting unsupported profiles or missing workers before publication.
Ordinary publication retains its original one-DLL payload, even with NT5 workers
left in the native build directory.

Combine this with the root host and shared-runtime component publishers, using
consistent version/output properties and the matching native artifact paths.
`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-DISTRIBUTION.md` records a fresh
layout produced by these targets and the already qualified SDK payload. CoreLib,
CoreCLR/JIT, hostfxr/hostpolicy and compression load from that layout on Windows
2000 and Windows 11. SDK overlays and legacy entrypoint configuration still need
separate composition; clean archives, worker symbols and native MSI installation
are not qualified by this component-publication step.

File-backed assembly loading at long analyzer shadow-copy paths is now fixed.
The Windows minipal file opener normalizes and retries long paths with an
extended prefix when needed, including hosts without a long-path-aware manifest.
For long managed-image paths on pre-Vista NT, the NT4/NT5/9x builds use the
existing validated IL mapper because that OS loader still rejects such DLL
paths. Ordinary short paths and the modern Windows OS-loader path are retained.
This does not extend native DLL or Win9x filesystem path support.

`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-ASSEMBLY-PATHS.md` records all
13 fresh-layout checks passing on Windows 2000 and Windows 11, including actual
compiler-server processing. The real collectible-loader suite detects the old
CLR failure and passes with the rebuilt CLR; an unmanifested native control
verifies the common file opener independently. Per-job compiler shutdown keeps
AAW tests bounded, and the existing Roslyn x86 virtual-memory admission guard
remains enabled.

`dotnet.exe` resolves hostfxr without loading it, then launches `dotnet-fxr.exe`
beside that DLL. This worker runs the normal SDK and framework resolution.
Before executing managed code it starts `dotnet-runtime.exe`, also beside the
selected hostfxr, with the selected runtime as its startup directory. Startup
imports establish native TLS; the second worker restores the original working
directory before replaying the original muxer command. SDK/global.json and
relative application paths therefore retain the caller's working directory.

The workers preserve argument quoting, redirected standard handles and the full
32-bit exit status. `DOTNET_HOST_PATH` identifies the original root `dotnet.exe`.
`Environment.ProcessPath` truthfully identifies the runtime worker; SDK code that
assumes the running executable always sits at the installation root needs to use
the host-path contract. Already-loaded runtime DLLs must match the selected
absolute paths; a mismatch fails without another relaunch. The helpers have a
private invocation protocol and cannot be renamed.

The launcher sets the private `DOTNET_LEGACY_HOST_LAUNCHER_PID` handoff. Before
managed startup, the runtime worker consumes it and publishes
`DOTNET_LEGACY_HOST_PROCESS_ID=launcher:worker`, with its own physical PID in the
second field. A new muxer or apphost launch establishes a fresh pair. MSBuild's
opt-in pipe-name adaptation accepts the launcher PID only when the second field
matches the current worker, so an ordinary child ignores an inherited pair.
Explicit endpoint PIDs retain their normal meaning. This does not alter
`Environment.ProcessId`, pipe ownership checks, ACLs or the node handshake.

Each private worker receives an inherited handle to its immediate parent with
only synchronization and process-query access. A native watcher terminates the
worker when its parent exits, releasing redirected handles and propagating
termination through the worker chain. The worker validates the handle, removes
its inheritance flag, and uses no managed code on the watcher thread. On Windows
2000 the existing NT5 `GetProcessId` adapter validates process handles because the
OS does not export that API. This is supervision of the private host workers;
application children retain their normal independent lifetime.

The parent-handle prefix is a private protocol change. Deploy the matching muxer,
hostfxr/hostpolicy and both workers together, and regenerate apphosts from the
matching template/host pack. Previously generated experimental apphosts cannot
launch the new workers without this prefix.

Normal completion, abrupt launcher/worker termination, redirected EOF and full
exit codes are qualified on Windows 2000 SP4 and Windows 11. Managed console
handlers receive Ctrl+C and Ctrl+Break through either host form. Real SDK Ctrl+C
cancellation also stops its external Exec task. MSBuild deliberately exits
immediately on Ctrl+Break; its root worker chain terminates, but arbitrary
external tasks may survive that forced abort.

Process queries and termination use the pre-Vista query-access mask on older
kernels. Their process-tree walk accepts equal pre-Vista creation timestamps
after checking the parent ID, and retains the discovered tree before terminating
any parent. This also fixes the general case where a child exits with its parent
before a later traversal can discover the child's surviving descendants. Tree
termination remains a best-effort operation, not containment of concurrently
created application children. Evidence, negative controls and limitations are in
`research/dotnet/sdk-msbuild-win2000-8b7439e74/PROCESS-LIFETIME.md`.

## Loader and API adaptations

Before Vista, dynamically loading DLLs with native static TLS is unsafe; see
[Microsoft's TLS restrictions](https://learn.microsoft.com/en-us/cpp/parallel/thread-local-storage-tls).
CoreCLR and the JIT use static TLS. The host DLLs also use it in their error
writers, the MSVC CRT's local-static initialization and RapidJSON. The FXR
worker therefore imports hostfxr, and the runtime worker imports all four native
DLLs at process startup. The root muxer imports none of them. Compiler thread-safe
initialization and the existing per-thread error writers are retained. The trusted
runtime startup directory supplies native dependencies through the legacy OS
loader; it is restored before application code. Startup dependencies follow the
legacy OS loader's normal rules. The existing restricted-load adapters remain
unchanged, and no PATH mutation or global DLL search setting is added.

The NT5 runtime worker also imports Secur32's `GetUserNameExW` at startup.
This lets the existing restricted system-module loader service managed user and
domain queries without broadening its search. This import is NT5+ and must be
omitted when extending native hosts to NT4 or Windows 9x. A User32 `EnumWindows`
startup import similarly supports `Process.CloseMainWindow`, which the SDK's
process reaper uses even when cancelling console applications. Without User32
resident, the restricted loader rejects that query on Windows 2000. The watch
qualification verifies the focused API before/after and real Ctrl+C cleanup.

On systems without the modern restricted-search APIs, the host can reacquire
only a module already resident at the exact requested absolute path. Other
loads retain the compatibility adapter's failure. Windows 2000 retains the
host's original module reference for process lifetime instead of using the
newer native pin operation. Modern Windows keeps native loading and pinning.

The host reuses the NT5 runtime's compatibility object. Additional adapters
cover exclusive-lock try-acquisition, synchronous initialization begin/complete,
system time and the host's existing-key `REG_SZ` registry queries. Async
initialization and other registry query flags/subkeys are not implemented by
these scoped adapters on Windows 2000; native implementations are used when
available. Registry strings retain type checks, buffer bounds and termination.

## Compiler checksum opt-in

The Windows cryptography implementation has an opt-in managed hashing path for
public compiler inputs on systems without CNG. Add this runtime configuration
property to the compiler's app-local configuration:

```json
"System.Security.Cryptography.UseLegacyManagedHashing": true
```

It reuses the existing browser SHA implementations for SHA-1, SHA-256, SHA-384
and SHA-512. SHA-1 is needed for tokens derived from public assembly keys;
SHA-2 supplies source, assembly and portable PDB checksums. Factory, span,
incremental and synchronous/asynchronous stream hashing use the same opt-in.
The default remains the Windows native provider.

This path is intended for public information. The SHA-1 implementation does
not protect private data. The Windows opt-in now streams through the existing
implementations using bounded scratch space, with deep state copies for cloning
and current-hash snapshots. It uses the same concurrency guard as the native
Windows provider. The browser wrapper retains its existing behavior. This is not
a general cryptography backend: keyed hashes, signing and TLS still need their
own support. The new memory, state, and known-vector tests pass on Windows 11;
legacy-guest large-file qualification of this follow-up is pending.

An unmodified AnyCPU Roslyn toolset ran on Windows 2000 through `dotnet.exe`,
compiled and executed a C# console program, and emitted a deterministic DLL
and portable PDB identical to the Windows 11 outputs. Use IL compiler
assemblies, rather than x64 ReadyToRun binaries from a host SDK. Those initial
checks use explicit reference assemblies; the SDK qualification below separately
covers project builds. Evidence and bounded checksum tests are in
`research/dotnet/sdk-compiler-win2000-6e8994ab536` in the surrounding workspace.

## Qualification and next steps

The x86 Release bundle passed seven checks on both Windows 2000 SP4 and
Windows 11: OS import audit, native synchronization/registry/clock contracts,
two-thread host error-writer isolation, `--info`, managed hello, the nine-group
CoreCLR probe and Fisl CLI. All 247 unique OS imports resolved on the actual
Windows 2000 guest. The ordinary host build with the option disabled also
passed `--info`, hello, the nine-group probe and Fisl on Windows 11.

The versioned-host follow-up adds flat/versioned controls on Windows 2000
and Windows 11, including SDK selection fixtures, exact versus patch framework
selection, working-directory and argument preservation, separate stdout/stderr,
high-bit exit codes, missing-framework errors, and Fisl. SDK selection fixtures
are small managed test applications, not claims of MSBuild/SDK functionality.
The real source-built IL SDK separately reports `12.0.100-dev`, and the
source-built MSBuild reports `18.15.0`. The SDK follow-up in
`research/dotnet/sdk-msbuild-win2000-8b7439e74` records the actual project checks.

## Experimental SDK configuration

MSBuild preserves its normal Windows 7 minimum unless the runtime configuration
explicitly enables:

```json
"Microsoft.Build.EnableLegacyWindows": true
```

Apply the option to both the SDK CLI and MSBuild runtime configurations. It
requires the ported runtime and currently admits only NT5 and Vista; it does not
opt NT4 or Windows 9x in. Older kernels use the runtime's processor count instead
of Windows 7 processor groups. NT5 node launches use MSBuild's native
`CreateProcessW` path with handle inheritance disabled, avoiding Vista's
`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`. Modern Windows keeps its existing launch
path. The actual MSBuild client/server handshake succeeds on Windows 2000.

The SDK's read-only workload information path reads installation records directly
and constructs the installer lazily. Requesting the installer still applies its
normal signature-verification policy. A private SDK uses `DOTNET_HOST_PATH` to
identify its root; `Environment.ProcessPath` remains the physical runtime worker.
Set `DOTNET_ROOT_X86` to that private root for generated x86 apphosts when no
system installation is registered.

Install matching framework reference packs, template packages under the root
`templates` directory, and SDK manifests. Redirect CLI and NuGet state into an
owned writable directory, disable diagnostic IPC and telemetry, and suppress
global-tools PATH changes and ASP.NET certificate generation. Use these
runtime configuration properties for the SDK entrypoints, including tools
launched separately such as NuGet.CommandLine.XPlat:

```json
"System.Globalization.Invariant": true,
"System.Globalization.PredefinedCulturesOnly": false,
"System.Runtime.UseLegacyWindowsClock": true,
"System.Security.Cryptography.UseLegacyManagedHashing": true,
"Microsoft.Build.EnableLegacyWindows": true
```

Allowing predefined culture names avoids localization-probe errors while
retaining invariant globalization; it does not provide localized formatting or
sorting. The hashing option is limited to the public-input scope described
above. Offline restore uses installed reference packs or an explicitly selected
local feed. Package trust and signature-verification policies remain intact.

Shared compilation uses the source-built AnyCPU Roslyn toolset and its matching
MSBuild compiler task. On Windows 2000, the NT5 CoreCLR compatibility resolver
redirects `CreateHardLinkW` to a handle-safe NTFS operation: the OS export can
leak a source handle after an overlong analyzer-cache link fails. Every failure
path in the adapter closes the source handle. Later Windows versions retain the
native API. The seven-case contract covers successful links, existing targets,
missing directories, long-path failure, extended paths, link identity and
post-failure exclusive reopen. This qualification is for CoreCLR; it is not an
additional Native AOT qualification.

Roslyn also uses its existing disposal-based listener cancellation path before
Vista, where `CancelIoEx` is unavailable. The source-built server's pending
listener now shuts down, and ordinary shared compiler requests succeed without
disabling analyzers or source generators. Seven existing listener tests pass on
Windows 11; an actual pending-listener probe fails before and passes after the
change on Windows 2000.

The follow-up in `research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-FOLLOWUP.md`
records these checks on Windows 2000 SP4 and Windows 11:

- Clean default shared compilation, generated apphost execution, `dotnet run`,
  and build-server shutdown.
- Template-created C# console project, offline restore, build, run and
  framework-dependent publish, including published apphost execution.
- Template-created Visual Basic console project, restore, build and run.
- Creation of a `.slnx` solution containing two C# projects and one VB project,
  followed by a forced three-node parallel build.
- Class-library packing, unsigned local-package installation into a fresh
  Windows 2000 cache, package-reference creation, consumer build and execution
  that loads the packaged assembly.
- Deflate, Gzip, Zlib, Brotli, Zstandard and ZIP round trips, plus the CoreCLR
  probe, Fisl and scoped launcher/worker pipe identity.

The testing follow-up in
`research/dotnet/sdk-msbuild-win2000-8b7439e74/SDK-TESTING.md` qualifies an actual
xUnit v2 template project: five discovered cases, four passing cases and a
deliberate failure propagated as exit code 1 with matching TRX counts. The
source-only project was restored from a local feed, compiled and executed on
Windows 2000; matching Windows 11 controls pass.

The subsequent `SDK-MTP.md` checkpoint qualifies the actual xUnit v3 template
with Microsoft.Testing.Platform 2.0.2: five discovered cases, four passing tests,
and an intentional failure returned as exit code 2 with matching XML counts.
A clean source build and test run also completes on Windows 2000. The SDK uses
listener disposal to cancel pending pipe accepts before Vista, where
`CancelIoEx` is unavailable. The registration ends before the connected message
loop starts. Eighty focused SDK IPC/lifecycle tests pass on Windows 11; actual
guest workflows exercise the legacy path. A separate readiness-driven Ctrl+C
fixture now also qualifies cooperative cancellation for that xUnit/MTP version:
the test observes its cancellation token in `finally`, the CLI returns 130,
SDK/test worker chains exit and redirected output reaches EOF on both Windows
2000 and Windows 11. See `SDK-MTP-CANCELLATION.md`; forceful cancellation and
newer invocation-control protocols remain separate work.

`SDK-FSHARP.md` qualifies the bundled F# compiler and FSI: template-created
project restore, compile, apphost execution, `dotnet run`, framework-dependent
publish, published apphost and FSI script execution all pass on both systems.
The private F# entry-point runtime configurations need the same invariant
legacy profile used by Roslyn; compiler DLLs and package contents are unchanged.
Applying only the invariant setting fixes the observed compiler startup failure.
`SDK-FORMAT.md` now qualifies normal C# project formatting through the separate
MSBuild build host: violation detection, whitespace and semantic style fixes,
clean re-verification, and build/execution of the corrected project. The two
formatter runtime configurations use the same existing legacy profile; no
formatter DLL or additional product source changed. Host controls select the
private SDK in their process-local PATH for nested build-host discovery.
`SDK-WATCH.md` qualifies console `dotnet watch` with live C# method-body edits
and `--no-hot-reload` restart on both systems. Ctrl+C stops the captured
application/watch host chains, output reaches EOF and the fixture restores its
source. Watch needs the same private runtime profile, its matching x86 ASP.NET
shared-framework dependency, and private MSBuild dependencies consistent with
the source-built SDK. This does not qualify ASP.NET hosting, Razor/Blazor edits,
browser refresh or every hot-reload edit.

`SDK-WEB.md` qualifies Razor Pages/class-library source compilation, scoped CSS,
static assets through project and local-package references, framework-dependent
publish, and headless component rendering on both systems. The standalone Razor
and static-assets tool configurations need the existing legacy runtime profile;
no additional product code changed for that checkpoint. Published static bytes
and endpoint semantics match the Windows 11 controls. Release defaults work.
Debug web builds need the explicit existing option
`-p:EnableHotReloadInRuntimeConfigDevFile=false`: browser tooling otherwise needs
unsupported CNG RSA key generation. Browser hot reload, HTTP/HTTPS serving and
IIS remain unqualified.

`SDK-BLAZOR.md` extends this with standard standalone Blazor WebAssembly builds
and real managed-trimmed Release publish on Windows 2000, plus matching Windows
11 controls. The actual guest-built output runs in a modern Windows 11 browser
(counter interaction and weather-data loading); this does not qualify a modern
browser on Windows 2000. The Blazor tool and separately staged ILLink tool need
the private legacy runtime profile. Publish explicitly selects that ILLink tree
through `ILLinkTasksAssembly`; original NuGet package archives and extracted
cache configurations remain unchanged. A scoped MSBuild Framework fix uses NT
path prefixes for long native attribute queries under the legacy opt-in on
NT4 through pre-Windows-10 NT hosts, explicitly excluding Windows 9x. This is not general MSBuild long-path support.
Default Debug browser tooling retains the CNG boundary above. Native Crossgen2,
wasm-tools, browser runtime AOT and optional native optimization remain unported
and unqualified. Focused Framework tests and real SDK workflows pass; the
broader MSBuild test run has documented failures. This is not complete SDK
qualification.

The NT5 runtime worker retains a Winsock startup import so the restricted loader
can reacquire the verified resident System32 DLL. The CoreCLR resolver uses the
existing NT5 `WSASocketW` inheritance adapter. Before XP, asynchronous connect
uses a nonblocking socket and bounded polling on a worker instead of unavailable
`ConnectEx`; it preserves blocking state and initial-buffer semantics and closes
the native connection on cancellation. The private
`System.Net.Sockets.UseLegacyWindowsConnect` switch can force this path for
modern-host regression tests; the default follows the actual OS version.

Default local NuGet restore succeeds with NU3003 signature warnings on this
Windows 2000 setup. Strict signature mode and explicit package verification
reject the same archives; the Windows 11 control verifies the selected archive
successfully. Compilation success does not qualify signature trust on the guest.

The test environment disables MSBuild node reuse and explicitly shuts down
servers. These results do not qualify arbitrary source generators, reusable
nodes, signed-package verification or online feeds, TLS and system trust,
workloads and installers, testing platforms/adapters beyond the qualified
xUnit/VSTest and xUnit v3/MTP workflows, arbitrary interactive or service
cancellation, automatic distribution packaging, single-file publishing,
self-contained workloads beyond the console checkpoint, or other
old-Windows SDK hosts. The overall SDK goal remains active. Earlier
native-host layout qualification remains in
`research/dotnet/sdk-host-win2000-b9f32db903e`; the initial app-local tests are in
`research/dotnet/corehost-win2000-20261220`.

## NT4 runtime follow-up

NT4's scoped runtime kernel resolver now supplies `GetLongPathNameW` to managed
P/Invokes; the same adapter also serves Native AOT. Its directory-entry expansion
preserves relative paths and supports the native sizing/in-place buffer contract.
This is needed by .NET path normalization of temporary names and MSBuild's direct
canonicalization query. Newer Windows forwards to the real native API.
The Windows CodePages provider uses `GetACP` for NT4's default ANSI code-page
query, preserving the regular `GetCPInfoExW` path on NT5 and newer Windows.
Full locale data and broader DBCS/EUDC qualification remain outside this checkpoint.

The research NT4 SDK now passes twelve startup/compiler/runtime command checks
on NT4 SP6 and Windows 11, plus nine direct path-adapter cases per OS. These include
actual MSBuild file-writing tasks, direct C# compilation and execution, bound C#/VB
launcher startup, Fisl, all 36 selected API groups and five compression roundtrips.
The SDK's managed composition/runtime-pack options also accept NT4. Both final
x86 source-composed profiles pass forty selected offline workflow checks on their
target OS (NT4 SP6 or Windows 2000 SP4) and Windows 11: C#/VB/F#, self-contained and
trimmed/managed-bundle publishing, local tools, FSI and semantic formatting.
Four additional watch checks per profile/OS pass real editing, restart, source
restoration and Ctrl+C cleanup. All 5,453 files of each final guest SDK are
hash-verified; both warm builds preserve 5,455 product/archive outputs. The full
SDK task project passes 264 tests with two Linux-only skips.

NT4 exposed missing NuGet environment-folder fallbacks and a false negative for
a 263-character runtime-pack native-attribute query. NuGet owns the folder fallback;
SDK composition selects an identity-matched producer from its pinned dependency
revision. MSBuild extends its opt-in native prefix gate to NT4 and excludes 9x.
The earlier independent directory-normalization fix remains and passes default,
restricted and .NET Framework regression tests. These fixes do not provide
general long-path support or qualify ASP.NET/IIS and online trust.

The old partial NT4 workspace was removed by the user; current installations are
separately verified trees. AAW unsafe-parent refusals remain a documented separate
follow-up. No guard or permission was bypassed. Exact artifacts, test prerequisites,
preserved timeout/capacity receipts, cleanup and remaining scope are in
`research/dotnet/sdk-shared-framework-composition/SDK-NT4-NT5-CHECKPOINT.md`.
NT6/x64 SDK composition remains unqualified. Later checkpoints below extend
NT4 workflows and add experimental 9x SDK hosting.
The overall SDK goal is active.

The broader tooling follow-up found a general multithreaded MSBuild bug: relative
project references could be shortened against the process sentinel CWD before
being anchored to the task's project directory. Resolving first fixes the false
MSB3202. Six new regression cases and 38 surrounding task cases pass on Windows
11; an NT4 old/new component probe confirms the fix. Updated source-composed
archives pass their forty-case Windows 11 controls, and the new Windows 2000 SDK
passes forty workflows, eight generator/analyzer controls and both source-only
xUnit/VSTest and xUnit v3/MTP matrices. Full NT4 rollout of this later engine and
its package-based tests still await disk headroom. These later results and exact
artifacts are in `research/dotnet/sdk-nt4-tooling/README.md`; the earlier checkpoint
above describes its explicitly named archives, not every current source change.

## Win9x native SDK-host prerequisite

The opt-in `CLR_CMAKE_LEGACY_WINDOWS_HOST=win_95` profile builds the x86 muxer,
apphost, hostfxr/hostpolicy and TLS workers using the existing Win95 CoreCLR
startup and application-local XMM helpers. Its bootstrap is separate from NT.
Win9x lacks the NT process-ID/handle-flag queries: the scoped bootstrap validates
process-object behavior and retains a non-inheritable private duplicate of the
inherited parent handle. This does not provide general NT handle contracts.

The selected host PAL uses the existing minipal UTF codec for CP_UTF8 on 9x:
Win95 rejects native UTF-8 conversion and Win98 encodes surrogate pairs as CESU-8.
This does not extend 9x filenames or command lines beyond the system ANSI code
page. The Win95 attribute fallback now preserves directory-only trailing
separators and forwards to the native ANSI API where available. Its exact
fallback passes seventeen focused cases on 95/98/11. Full CoreCLR/AOT products
need separate integration checks; the later v6 native CLR build includes this repair.

The native-host prerequisite passes eight launch/argument/import checks, fifteen
parent-handle cases and an SDK-bound AppLocal apphost launch on Windows 95 OSR2.1,
98 SE and Windows 11. Twenty-one scoped UTF-8 cases pass on each. These tests use
explicitly recorded earlier CoreCLR/BCL inputs, with the current managed checksum
assembly added for compiler tests. The later v6 native rebuild is recorded below.
Default, NT4 and NT5 native profiles still compile.

Unmodified Roslyn from the tested NT SDK passes version, compile/portable-PDB,
run and invalid-source checks on Windows 95, 98 and Windows 11, with byte-identical
DLL/PDB outputs in matching fixtures. Win95 positive compilation takes about
205 seconds, exceeding the original three-minute launcher deadline. The earlier
runtime failure is preserved without claiming its exact cause. Temporary XMM
observers were removed and the normal helper independently verified before the
successful tests. Runtime source contains no diagnostic emulator logging.

The separate `CLR_CMAKE_LEGACY_WINDOWS_LIBS=win_95` profile builds the compression
DLL with the static CRT and existing Win95 DLL startup adapter. Native C uses
`/arch:IA32` and zlib-ng uses its generic implementations, avoiding CPU-only SIMD
dispatch that assumes OS XMM support. This does not change the managed ISA baseline
or qualify unrelated native libraries. Native import checks, ZIP creation/extraction,
Deflate/GZip/ZLib/Brotli round trips and damaged-GZip rejection pass on 95/98/11.
Default, NT4 and NT5 compression profiles still compile.

The v8 checkpoint rebuilds the Win95 native CLR/JIT/facades and hosts, retaining
explicit managed-assembly provenance. Win98 also omits PE TLS callbacks, so the
DLL entry now delivers ordinary thread notifications on both 95 and 98. These
allow C++ TLS destructors to unlink CoreCLR EBR records before thread storage is
freed. During terminating-process detach, cleanup is left to the OS rather than
waiting for runtime/CRT locks whose owners may already have been stopped. Native
NT callbacks are not duplicated; explicit-unload dispatch remains available.

The normal, uninstrumented v8 products pass all eight launch/import checks and
nineteen filesystem/compression/JSON/clock/threading cases on 95/98/11. Win98
passes the entire API batch three times. Exact-production callback dispatch and
real static-CRT thread-lifecycle checks pass on all three systems. Earlier v6 GC
faults, v7 shutdown hangs and logging-sensitive diagnostic passes remain separate
historical evidence; they are not relabeled as successful v8 tests.

Win9x runtime configurations must include the existing
`System.IO.UseWin32DirectoryEnumeration` option and other Win9x profile settings.
The earlier fixture omitted it, causing an NT directory-handle error during ZIP
enumeration; the complete private profile passes. The v6 fixtures carry those
settings explicitly, including the portable thread-pool selection.

The SDK now has an experimental `LegacyWindowsHost=win_95` composition profile,
including the private runtime pack and app-local XMM startup helpers. Runtime
publication includes the Win9x workers and helpers; the three helper DLLs use
normal version resources. Structured hosting also needs the ANSI fallback for
`GetFileAttributesW`, whose Win98 system export is a Unicode stub.

This is not complete 9x SDK support. The source-composed v9 SDK passes 52 selected
workflow checks on Windows 11 and Windows 98, including console/VB/F# development,
isolated self-contained/trimmed/managed single-file outputs, local tools, FSI,
semantic formatting, watch-help, solution references and library pack. Actual Win9x CLI builds default to serial in-process
MSBuild and local compiler processes. Modern multithreaded routing can create
task sidecars requiring unsupported NT identities and pipe servers; it is not
qualified on Win9x. NT and current-Windows defaults retain their existing paths.

The public-checksum follow-up now hashes the original 208 MB SDK archive on
Windows 95 with 10,700 allocated bytes, and on Windows 98 with 12,508 bytes.
It reuses existing algorithms and adds no general crypto backend. Windows 95
runs basic SDK commands, but larger combined copy/inventory jobs can fail or
crash. A serial compiler control passes with normal intrinsic settings under an
observational helper. The complete v9 Win95 installation is now independently
hash/inventory verified, but its original fresh template creation exits -1.
A later native debugger capture identified an overflowing CopyContext fallback
during GC thread restoration: Win95 OS exception contexts lack the modern
512-byte ExtendedRegisters area. The source fix bounds the copy by available
source/destination flags. Guard-page controls reproduce three original faults
and pass with the fix. Temporary source-built CoreCLR now passes fresh normal
template creation and a 16-collection floating-point/thread-suspension control
on 95/98/11; all original SDK DLLs are independently verified after restoration.
No intrinsic default or CPU baseline changed. See
`research/dotnet/sdk-win95-composition/copy-context-fix/README.md`. Frozen v10
predates this fix. Kernel32 dialogs and bounded timeout receipts are retained.
Windows 98 also has unresolved intermittent startup/shutdown failures despite
separately passing retries.

Redirected console input/output must skip the unsupported Win9x code-page setters.
Implicitly executable mappings must recognize Win98/ME as well as Win95; this is
needed by FSI's memory-loaded generated assembly. Roslyn's .NET MSBuild host uses
anonymous child stdio pipes only on actual Win9x, with a bounded readiness marker;
the SDK selects two matching pinned implementation DLLs for dotnet-format.

Win9x also rejects a wait-any array containing the same kernel object twice,
including distinct duplicated handles. The
[portable wait-thread implementation](../../../src/libraries/System.Private.CoreLib/src/System/Threading/PortableThreadPool.WaitThread.cs)
therefore limits actual Win9x to one user registration per native wait thread;
NT/Unix retain their prior capacity. This costs extra legacy wait threads and
does not extend direct duplicate-object WaitAny calls. The affected thread-pool
test project has 71 passes/two expected skips on Windows 11, and all four
same/aliased safe/unsafe registration controls pass on 95/98/11. Source-built
CoreLib and SDK watch fixes also pass Win98/11 polling edit/restart/cancellation
and cleanup controls. Fresh source-composed SDK v11 includes these and the
bounded-context fix. Its archive and separate Win98 installation verify all
5,461 files; 60 fresh Win98 workflows pass. Win95 recovery preserved and repaired
one different file, then independently verified every hash and exact inventory.
The original bulk-copy exit remains unknown. With the verified artifact, Win95
passes info, fresh console creation, offline restore, direct C# compilation and
execution, incremental MSBuild, and a full rebuild with the normal analyzers.
The full rebuild takes 695,563 ms, beyond the initial ten-minute test ceiling;
the successful control uses a twenty-minute bound. Run, publish, the published
apphost and shutdown also pass, completing all eight basic workflow categories.
Nine fresh VB/F# template, offline restore, Release build, execution and shutdown
controls also pass; the F# build retains two existing locale-name warnings and
has no errors. All nine advanced publishing categories also have passing
ordinary v11 receipts, including fresh trimming and isolated single-file runs.
The original intermittent trimming access violation and Win16 kernel fault
remain unexplained. Local tools and FSI pass; broader qualification continues.
Fresh formatter controls pass on Win98/11;
the first fresh Win98 watch control fails and its verbose retry passes.
Windows 11 also retains intermittent loader/shutdown failures despite retries. See
`research/dotnet/sdk-win95-composition/registered-waits-fix/README.md` for the
native failures, exact components, test commands, restoration and scope.

Installed tool shims need the app-local XMM helper, just like ordinary apphosts.
The SDK now copies it without overwriting conflicting shared files. Broader
generator/analyzer, package-test, live-watch and cancellation workflows still need
guest qualification.
See `research/dotnet/sdk-win95-composition/CURRENT-SDK-STATUS.md`. Earlier native
runtime and Roslyn checkpoints retain their own exact artifact scopes in
`research/dotnet/sdk-win95-host/README.md` and
`research/dotnet/sdk-win95-roslyn/README.md`.

NT4's obsolete intermediate SDK was removed by another agent through AAW using
DOS aliases after the user reported a path-length issue. Shorter roots/leaves and
parent aliases are preferred while retaining required SDK layout. A later two-DLL
replacement was still refused by AAW despite short parent aliases; independent
readback confirms those retained SDK bytes are unchanged. A fresh corrected SDK
is now hash-verified in `N4C90F2E/P`, with forty new workflow checks, eight real
generator/analyzer checks and four live-watch checks, followed by another full
5,453-file integrity verification. NT4 package-based tests await more disk
headroom: ordinary hash-checked cleanup of completed publish copies was also
refused on a short path. No AAW guard, ACL or permission was changed. See the
separate research AAW follow-up.


### NT4 x86 thread-redirection state follow-up

The NT4 backend must preserve live FP/SIMD state itself during managed-thread
redirection. Native owned-thread probes establish that NT4 GetThreadContext
returns success and retains the requested extended-state flag, while leaving
the XMM area untouched. Windows 2000 and Windows 11 return the seeded registers.
NT4's OS exception frame also lacks that extension. The bounded CopyContext
fallback avoids overwriting the short frame; the NT4-only assembly branch saves
live state before C++ helpers, and restores it immediately before exception
continuation. The existing EBP-relative context-pointer slot is unchanged.

Native builds pass with zero warnings/errors. Exact-function guard-page tests
pass on NT4 and the host. The original, previously failing GC fixture passes
thirteen ordinary NT4 processes and three Windows 11 controls: at least 208 and
48 forced compacting collections respectively, with checked floating-point
workers, no debugger/logger and no GC/intrinsic override. Generated-code review
confirms no XMM writes after the final restore call. Six host SDK/MTP controls
also pass, including expected positive/negative report counts; the temporary
host DLL is restored. A subsequent complete NT4 context3 SDK archive verifies
all 5,453 files and the corrected private pack, then passes fifty host controls,
including live-watch and MTP. Native NT4 scheduler controls and the exact restore
helper's guarded buffers, register ABI and four measured stack-guard growths pass;
their guest payloads are removed. The user reports AAW's directory/compression
checks fixed; after the subsequent deployment, normal compressed-file
replacement, restoration and hash-checked removal work. The complete context3
SDK also passes fifty NT4 controls, including MTP and live watch. See
`research/dotnet/sdk-nt4-context-composition/README.md` and
`research/dotnet/sdk-win95-composition/nt4-xmm-fix/README.md`.

The Win95 software register file requires its own audit; this NT4 correction
does not change its emulator or claim to qualify untested Win95 workflows.
No GC default, intrinsic default, or CPU minimum changed.

### Current native-host and complete NT5 SDK follow-up

Legacy native relays now treat only `ERROR_INVALID_HANDLE` while duplicating a
standard handle as an absent stream; all other failures remain errors. NT4's
additional VSTest fixture exposes this in a separately bound MSBuild launcher.
Rebinding that launcher passes discovery, positive/negative tests and shutdown
on NT4. All temporary overlays are restored. Focused five-case native-host
startup controls also pass on Windows 95/98 and Windows 11; those systems
tolerate the original deliberately closed-input case, so only NT4 reproduces it.

A complete source-composed NT5 SDK with matching corrected hosts/templates and
private runtime pack passes 76 ordinary controls on both Windows 2000 and
Windows 11: C#/VB/F#, self-contained/trimmed/single-file publishing, local tools,
FSI, semantic formatting, MTP, VSTest, actual watch edit/restart/cancellation,
parallel diamond-project graphs in `.sln`/`.slnx`, packing, source generators and
analyzer positive/negative/recovery cases. The reports check expected test counts. All 5,453 SDK hashes
and the exact inventory match independently before and after guest testing.
The retained first NT5 publication fixture failure required correcting NT4-only
facade names in the test; it did not require a product change. See
`research/dotnet/sdk-nt5-stdio-composition/README.md` for exact artifact/provenance,
the long first build-group lifetime and the later server-cleanup control.

The corresponding complete NT4 archive passes all 76 guest and Windows 11
controls, including VSTest discovery and positive/negative cases, twelve parallel
project-graph/solution/pack controls and eight generator/analyzer recovery cases. After the
deployed AAW worker fix, normal guarded application of all twelve replacements
and the private-pack delta succeeds, including the formerly refused deep Host
template. Full independent readback matches all 5,453 hashes and the exact
inventory before testing, after the first 56 cases and again after all 76.
Earlier refusals/rollbacks
remain preserved in `research/dotnet/sdk-nt4-context-composition`.
Win95's unchanged v11 SDK now passes 60 ordinary categories, including twelve
solution/project-graph cases and eight generator/analyzer negative/recovery controls.
Its four-project `.sln` full rebuild takes about 26 minutes within a distinct
bounded control; the `.slnx` build is incremental. Its earlier intermittent native/Win16
faults remain unresolved. These are selected private
legacy profiles, without qualification of online package trust or native SDK
workloads, and do not change ordinary platform support or CPU/GC defaults.


## Cross-profile runtime baseline

The application-target hierarchy requires the 9x profile to run on Windows
95/98, NT4 and later NT; NT4 need not run on 9x, while 9x/NT4/NT5 run on NT5.
A matching source-built x86 Win9x runtime and ordinary bound apphost now pass
focused controls on Windows 95/98, NT4, Windows 2000, XP x86/x64, Windows 7 and
Windows 11. Process APIs, codecs, sockets and checked FP/SIMD/exception state
during GC are covered. Windows 7 and Windows 11 also pass AVX2/YMM state checks;
four older NT guests explicitly skip that unavailable ISA. Every final guest
runtime byte is checked independently. No GC or ISA override is used.

The corrections remove static Tool Help loader dependencies, select Win9x
process handling only on an actual Win9x kernel, reuse older NT queries, preserve
socket inheritance flags, and restore complete native saved contexts on NT5+.
Win95 keeps its software XMM backend and bounded exception-frame handling.
Normal DLL loading remains first; a DLL-search update is not treated as proof
that the UCRT is installed. Exact inputs, failures, tests and qualification limits
are in `research/dotnet/sdk-win95-composition/win9x-on-nt4/README.md`.

These components are not in frozen SDK v12. The private SDK now has a
`LegacyWindowsTarget` selector, preserves stock modern apphost templates, and
adds OS-aware runtime defaults to selected legacy applications. Frozen SDK16
supplies the 9x and modern x86 templates plus a matching 9x runtime pack. SDK20
adds the independent NT4/NT5/NT6 bundles described in the SDK composition guide; native x64 qualification
remains separate. Unsupported or missing combinations fail explicitly instead of
selecting the SDK host's pack.

`System.Runtime.UseLegacyWindowsCompatibility` retains native culture/ETW on
Vista and later, native clocks and CNG SHA on Windows 8 and later, and NT
enumeration on actual NT. Generic handle null checks use an explicit check when
compatibility mode is enabled, preserving behavior on newer NT as well. CoreCLR
reads this bootstrap choice from immutable native runtime configuration: taking
AppContext monitor locks here recurses through the handles used by inflated locks.
Specify `System.Runtime.InteropServices.UseExplicitGCHandleChecks` in runtimeconfig
or a RuntimeHostConfigurationOption to override it; managed AppContext.SetSwitch
is not the configuration path for this bootstrap option.

The final eight-system runtime matrix has 98 passes, with all original guest DLLs
restored and independently checked. SDK16 independently matches all 5,463 archive,
producer and private-pack files. Fresh Windows 2000 and Windows 7 installations
match every expected hash and their exact inventory before execution. The SDK
passes 96 Windows 11 and 92 Windows 2000 workflow checks, plus 21 Windows 7
application/API/publication checks. These cover automatic defaults, languages,
isolated trimming/single-file publishing, local tools, semantic formatting,
parallel solutions, generators/analyzers and both source-built test runners on
Windows 2000/11. The Windows 11 application controls also switch default/modern
targets in the same intermediate directory and verify self-contained hashes.

The native muxer/apphost use the ordinary in-process path on Vista and later,
preserving Process.Start().Id and the managed child's Environment.ProcessId.
Older or unknown kernels retain startup-TLS workers. All four parent/child
muxer/apphost combinations pass on Windows 11, and all seven guests pass native
startup checks with their original test hosts restored. The retained SDK15
Windows 11 trimming hang/server fallbacks are absent from the completed SDK16
host controls. Other fresh SDK profiles, live watch, x64, external ETW/profilers,
native workloads and full AOT still need separate qualification. Offline signed
test-package restore warnings do not qualify online package/certificate trust.

SDK target tests additionally cover explicit overrides, scope/architecture errors
and same-directory apphost target switching with equal-timestamp templates (145
passes). The new native hosts allow ordinary modern apphosts to load the private
FXR/runtime, while retaining startup TLS workers below Vista. Exact evidence,
retained failures and remaining work are in
`research/dotnet/sdk-win95-composition/target-selection/README.md`.

## SDK21 default-profile follow-up

The 9x CoreCLR must also resolve managed P/Invokes on NT4. NT4 has no
`GetLongPathNameW` kernel export. [The resolver](../../../src/coreclr/minipal/Windows/Win95Compat.c)
now exposes the existing fallback for that missing export, while retaining
native exports on newer hosts and ordinary lookup for application DLLs.
Installing the default 9x SDK through DOS aliases exposed the omission during
SDK startup. A guarded one-DLL control fixes the startup and verifies restoration
of the original runtime. SDK21 contains the corrected source-built runtime and a
new `12.0.0-dev.win95.21` private pack, with unchanged matching CoreLib.

Every one of the 6,045 installed SDK21 files and its exact NT4 inventory match
before 21 fresh consumer/API/publication controls pass. The same default pack
passes eight API modes each on Windows 2000, Windows 98, both XP guests and
Windows 7; modern Windows 11 behavior is checked separately. These x86 controls
do not qualify native x64 SDKs, native workloads or a fresh Windows 95 SDK.
See `research/dotnet/sdk-win95-composition/target-selection/SDK21-CHECKPOINT.md`
for exact evidence, storage retirement and remaining qualification work.

## SDK22 workflow follow-up

SDK22 changes only the formatter DLL from SDK21, fixing absolute project-path
normalization on ordinary Windows as well as NT4. CoreCLR, CoreLib, native hosts
and private packs are unchanged. The combined SDK21/22 NT4 matrix passes 96
consumer/tooling/publishing/watch controls, including parallel builds, generators,
both test runners and isolated trimming/single-file execution. The fresh Windows
2000 consumer/formatting/watch pass has 37 controls. All 6,045 final SDK hashes
and exact inventories match on both NT guests after their main workflows.

The fresh Windows 98 SDK22 installation also matches all 6,045 file hashes and
the exact inventory. Its 55 new controls cover consumer APIs and self-contained
publishing (21), C#/VB/F# templates and compilers, FSI and SDK entry points (19),
offline local tools and semantic-format/apply/readback (12), and live-watch
restore/restart/shutdown (3). Template creation no longer emits
the implicit-OS binding warning. Watch explicitly uses polling with hot reload
disabled and verifies source restoration, owned process cleanup and pipe EOF.
These results remain separate from SDK16's earlier broader Win98 matrix.
Live hot reload and restart additionally pass on Windows 11, Windows 2000 and
NT4, with restored source, owned process cleanup and pipe EOF verified. The
pre-Vista TLS-worker path remains; newer hosts use the ordinary in-process path.
Fresh Win95 remains blocked on filesystem recovery. Scope and exact evidence are
in `research/dotnet/sdk-win95-composition/target-selection/SDK22-CHECKPOINT.md`.

## Locked-page flush quota follow-up

Fresh SDK22 installations on Windows 7 and XP x86 also match all 6,045 hashes and
their exact inventories, then pass 56 workflow controls each. Both actual hot
reload and restart pass. The observer permits bounded 75/60-second startup/edit
waits for cold VM builds; process, PID, source-restoration and EOF assertions are
unchanged. Win7 tests retain native globalization. The supplied patched XP guest
exposes one processor to .NET; these results do not prove vanilla XP API availability.

An additional source-built CoreCLR corrects an XP x64 FSI launch failure in the
legacy write-buffer flush fallback. `VirtualLock` failed with locked-page quota
error 1453, causing the existing fail-fast path. On that exact error, the fallback
now increases the process minimum working set by one page and retries once;
the locked page and both protection changes remain mandatory. Working-set APIs
are dynamically resolved, preserving older loader requirements. The separate
9x, NT4 and NT5 implementations receive the same correction. Other failures remain
fatal. This follows the documented [VirtualLock quota model](https://learn.microsoft.com/windows/win32/api/memoryapi/nf-memoryapi-virtuallock).

All 60 native controls pass across x86/x64, including original quota failures,
successful recovery, overflow, missing APIs, unsuccessful retries and retained
fatal paths. The rebuilt Win95 CoreCLR passes eight XP x64 controls: original
FSI execution, a simple script, correct failing-script diagnostics, plain/event
managed launchers, four-worker server-GC/handle/emit stress, MSBuild and shutdown.
No debugger, startup hook or GC/ISA override is used in that qualification.
The original SDK22 CLR and F# inputs are restored and independently hash-checked.
The corrected CLR `fcaa5ffc196a0e45fbd2112a020eb44f8fe47cad967503c63ab7f336b76028c2` is now
composed and qualified in SDK23, as recorded below.
See `research/dotnet/sdk-win95-composition/target-selection/sdk22-fsi-xp64-investigation/README.md`
for the original failures, controls and exact receipts. No global OS settings,
worker policy or VM snapshots were changed.

## SDK23 integrated qualification

The quota correction is now in a complete source-composed SDK and separate
9x/NT4/NT5 private runtime packs, with their matching frozen CoreLib/JIT/host
inputs. SDK23 contains 6,045 files (764,393,244 bytes); its archive SHA256 is
`5b0aec47afb8cbc3736de3efbe4c7af4010945ca2e577fdfe63e7ce0ce05074e`.
All producer/archive/extracted file bytes and the four private packs match.
The source SDK build has zero errors and the same 24 existing warnings.

The complete product passes 79 Windows 11 controls, 52 on Windows 98, and
56 each on Windows 2000, Windows 7 and XP x64 (x86 SDK). These cover generated
application defaults, common runtime APIs, publication, C#/VB/F# compilers, FSI,
semantic format and local tools; the 56-control sets include real hot reload and
restart. The rebuilt NT5 pack separately passes eight API modes on Windows 2000
and XP x64. The NT4 pack passes eight API modes on NT4.

The full NT4 SDK is installed at the user-authorized `S:\DotnetScratch\D23`,
using the new NTFS scratch volume. It passes 18 integrated commands, including
F#, 9x/NT4 self-contained publication, exact selected-pack identities/native CLR
bytes and a complete post-workflow file/inventory readback. The archive and
bootstrap utility use ordinary C:-workspace AAW uploads/client hash checks; S:
is outside AAW's file API and is checked by the source-qualified readback
utility. The original C: SDK is preserved. AAW configuration was not changed.

All 60 strengthened native controls pass, and complete 9x/NT4/NT5 x86 plus NT5
x64 compatibility translation units compile. The first NT4 build exposed a
resolver-helper error hidden by the original isolated stub; the corrected NT
copies use their normal direct dynamic-lookup pattern. No GC/ISA defaults were
changed. Isolated x64 probes do not imply x64 9x/NT4 product support.

XP x86 passes 52 ordinary controls and a fresh hot-reload/restart workflow, but
its first watch build hit an unexplained Roslyn `0xC0000096` exception. Four
SDK22/23 direct compiler controls pass; the original failure remains retained
as intermittent. Windows 95 again hit a Kernel32 dialog during read-only
transport auditing before .NET execution. It recovered after an authorized
reset/automatic ScanDisk; verified-bootstrap/in-process audit is being tried.
The in-process Windows 95 audit also hit Kernel32 after more than 4,000 files,
so a transport-only cause is unproven. Its current VM has 480 MiB/one CPU and no
explicit file-cache limit. A host-only cache-cap proposal is prepared, without
changing guest settings. The Win98 polling observer also has a retained marker-
move failure and a passing timestamp-instrumented rerun. These outstanding
issues keep the goal active. Historical Win95 results do not
qualify SDK23. Native x64 SDK, desktop UI, ASP.NET serving and native workloads
are not implied by these x86 checks. See
`research/dotnet/sdk-win95-composition/target-selection/SDK23-CHECKPOINT.md`
for exact receipts, retained failures, storage and cleanup boundaries.

## SDK24 architecture-specific library inputs

Razor compilation exposed an x64-optimized regex assembly in the x86 SDK23
framework. Its managed IL had folded `IntPtr.Size` to eight, although the x86
CoreLib correctly reports four. A fresh x86 framework rebuild fixes the reduced
compiled-regex control; the unchanged SDK23 still reproduces the failure.
Earlier passing workflows do not establish that SDK23 supports every SDK task.

When composing a runtime from prebuilt libraries, pass
`UseRuntimeLibraryProjectReferences=false` and set
`LibrariesSharedFrameworkBinArtifactsPath` to a frozen directory containing
only the target architecture's framework DLLs, with a trailing path separator.
CoreLib retains its separate input path. The normal project-reference build
remains the default. `BuildProjectReferences=false` alone still collects project
output paths; `UseRuntimeManagedProjectReferences` controls CoreCLR artifacts
and does not select the library source. Missing or empty prebuilt inputs fail.

SDK24 and all four private packs use 180 frozen x86 framework assemblies, with
all corresponding publisher/package hashes checked. Their native hosts, CLR,
JIT and CoreLib inputs are preserved. The archive contains 6,045 files and its
SHA256 is `a42b45f2bf96ccac2cd2249d9409738d635dc6e16b62e26242e3c0fe6dbf79ee`.

The full SDK passes 79 standard plus 52 advanced Windows 11 controls, and
56 standard/watch plus 40 advanced Windows 2000 controls. These include real
hot reload/restart, isolated/trimmed/single-file publication, project graphs,
generators/analyzers, local tools/formatting and actual VSTest/MTP discovery,
positive tests and deliberate failures with checked report counts. Both also
pass Razor compilation/publication and a public-API regression app for compiled
regexes, dynamic methods, expressions and file-local types.

NT4's complete SDK at `S:\DotnetScratch\D24` passes 18 integrated commands,
both 9x/NT4 self-contained outputs, Razor and the regression app, plus six
VSTest and six MTP commands with report counts. Its MSBuild server warning
retains the working in-process fallback. AAW now uses
`S:\AgentAccessWorker\workspace`. Saved C: tracker paths were reconciled
with live status and baseline hashes; no bootstrap overlay or AAW configuration
change was required. The obsolete transport archive was removed after readback.

Windows 7 and both XP guests pass 56 workflow controls each, including both
live-watch modes. XP x64 runs the x86 SDK under WoW64. Windows 98 passes 55
standard/polling-watch controls and 28 serial graph/generator/analyzer and
publication controls. All 6,045 SDK hashes and 817 payload directories match
again after the workflow batches on all seven of these systems. The Windows
98 observation timeouts were reconciled by exact accepted request identities;
the successful commands were not replayed.

On Windows 98, MTP discovery, passing tests and a deliberate failure work via
`dotnet run`, with independently read XML counts. The dedicated `dotnet test`
controller and existing MTP MSBuild hook still require unavailable named pipes.
The SDK's newer HTTP gateway uses Windows HttpListener/HTTP APIs and is not a
simple 9x alternative. See
`research/dotnet/sdk-win95-composition/target-selection/SDK24-WIN9X-TEST-RUNNERS.md`
for working commands and the precise transport boundary.

The regression app also passes 36 assertions on Windows 95 and 98 using a
separate 198-file runtime checked before and after execution. Windows 95's
current result remains runtime-only; fresh full-SDK qualification is pending.
The cache-cap experiment was still awaiting approval at the SDK24 checkpoint;
no system setting changed in that qualification. Current Windows 95 diagnostics
are recorded below. The earlier intermittent watch failures remain unexplained. See
`research/dotnet/sdk-win95-composition/target-selection/SDK24-CHECKPOINT.md`
for exact scopes, packaging regression controls, provenance and remaining work.


## SDK27 loader and tooling follow-up

The source-built VSTest integration replaces the earlier fixture DLL patches.
The private SDK validates three selected components from the owning VSTest
repository and uses actual source-built Test SDK/testhost packages. Optional
artifact post-processing is disabled only on actual Windows 9x, where its
private-directory requirement is unavailable; NT retains the ordinary behavior.
This does not update older testhost versions pinned by other projects.

XP x64 exposed another incorrect capability assumption: FLS is present before
the newer DLL-search flags. The CoreCLR adapters now route explicit managed
`kernel32!LoadLibraryExW` calls through a separate adapter. CoreCLR's internal
native loader retains its existing old-NT retry sequence. The Win9x profile
also recognizes the resident NT loader module on actual NT and resolves the
WOW64 system directory dynamically. Native AOT retains its original adapter
behavior; the CoreCLR distinction is conditional on its existing profile define.

The corrected NT4 runtime passes the loader probe and VSTest discovery,
positive and deliberate-failure cases on NT4. The corrected NT5 runtime passes
the same cases on Windows 2000 and XP x64. Both also pass the Windows 11 probe.
Separate compile controls pass for Native AOT's NT4 x86, NT5 x86/x64, Win95 and
Win98 branches; full Native AOT application reruns are not claimed by those
compile controls.

SDK27's archive and four private runtime packs preserve all 180 qualified x86
framework assemblies, the JIT, CoreLib and hosts. Windows 11 passes the real
source-package VSTest workflows, fresh C#/VB/F#/FSI tooling checks, all five
target selections and self-contained publication/run checks for the four legacy
profiles. Exact source hashes, guest matrices, archive proofs, negative controls
and retained limitations are recorded in
`research/dotnet/sdk-win95-composition/target-selection/SDK27-LOADER-CHECKPOINT.md`
and `research/dotnet/sdk-win95-composition/CURRENT-SDK-STATUS.md`.

This remains an x86 SDK, including on XP x64 and Windows 11. NT4, Windows 2000,
Windows 98, XP x86/x64 and Windows 7 each pass seven source-package VSTest
workflows and 19 fresh language/tooling checks. All 6,045 product hashes and
817 payload directories match again after those tests.

Windows 95's AAW history was externally reconciled. Fresh isolated controls pass
the loader probe, exact discovery and positive/deliberate-failure TRX checks,
with all 390 payload hashes matched. This agent did not prune history records.
The separate full-SDK uncapped trial completed archive readback and all 6,045
immediate extraction readbacks; the child exited 0. A subsequent Kernel32 dialog
and AAW loss prevented final outer-job completion, so this is not a successful
full-SDK qualification. A temporary, explicitly approved 64 MiB Vcache cap
allowed complete installation and all 19 language/tooling checks to pass,
including C#/VB/F# compilation and execution plus an FSI private-runtime check.
The original SYSTEM.INI was restored, with exact live-file/backup verification
and fresh checks after normal boot. With original 480 MiB RAM and 128 MiB VRAM,
all 19 cold-start language/tooling checks and seven real SDK-driven VSTest
checks subsequently pass. Final native verification matches all 6,045 files
and 817 directories. The diagnostic launcher disables runtime diagnostics;
this is execution qualification, distinct from unmodified default startup.
The installation was originally populated during the capped experiment.
Repeating uncapped extraction still faults before outer-job completion, so
that installation path remains unqualified. Later scalar, CRT-free native
directory-copy observers also fault without loading CLR. Reconciled exact
receipts show both child copies completed with exit 0 and no job cleanup
failure; their full destination hashes still need checking. Reducing RAM to
256 MiB did not prevent the observer fault. Its responsive dialog identifies
an invalid page fault in the AAW worker's WS2_32.DLL. This narrows the transport
failure without establishing the cause of the earlier Kernel32 faults. The temporary
RAM change is restored to 480 MiB. No production cache or hardware workaround
has been added. See
`research/dotnet/sdk-win95-composition/target-selection/sdk27-win95-io/README.md`.
The MTP 9x named-pipe controller/MSBuild boundary and SDK toolset dependency
audit warnings remain.

## SDK28 native runtime follow-up

The Win9x and NT4 `GlobalMemoryStatusEx` compatibility adapters now forward to
the real Kernel32 export when present. Their legacy fallback cannot represent
modern machines' full memory. Invalid-size behavior and the missing-export
fallback remain checked. Focused native controls pass all seven legacy VMs;
the complete NT4 adapter is also linked and executed on NT4. Modern-host
controls reproduce the old truncation and verify the corrected result.

The Win9x-profile debugger controller is disabled by default only on actual
Win9x, where initialization returned ERROR_CALL_NOT_IMPLEMENTED and prevented
CoreCLR startup. Explicit disable continues to work; explicit enable retains
the unsupported failure. Windows 11 still creates its debugger helper by
default and when explicitly enabled. An isolated, fully hash-checked runtime
passes these controls and the SDK managed entry point on Windows 95 and 98.

SDK28 contains matching source-produced Win9x and NT4 runtime packs. Its NT5
and NT6 packs, 180 frozen x86 framework assemblies, JIT, CoreLib and native
hosts remain unchanged. All 6,045 archive files match the producer and an
independent extraction. Windows 11 passes the 26 language/tooling and real
VSTest commands, all five target selections, four self-contained publications
and default-startup controls, followed by complete product readback. NT4,
Windows 2000, Windows 98, XP x86/x64 and Windows 7 each pass a fresh 26-command
SDK28 workflow matrix and complete final hashes/inventory. The workflow
launcher clears diagnostic environment overrides. NT4 also publishes and
runs both rebuilt private packs with matching CLR hashes and pack versions.

Windows 95 also passes all 26 SDK28 workflows, followed by fresh-home and
repeat first-use controls with certificate generation and workload integrity
at their defaults. Global PATH registration, telemetry and background workload
update notices remain disabled in those isolated controls. First-use workload
integrity reports a nonfatal warning; workload installation/repair remains
unqualified. The certificate-install message is not independent certificate
or cryptographic proof.

Final native readback again matches all 6,045 files and 817 directories. A
clean shutdown/cold boot follows; fresh OS readback confirms byte-identical
original SYSTEM.INI, no Vcache limit, 480 MiB RAM and 128 MiB VRAM. This is
ordinary SDK execution with original settings, separate from the still
unqualified uncapped managed ZIP-extraction path. Native directory deployment
completed with exit 0; later observer faults required recovery before its
independent verification. Consult
`research/dotnet/sdk-win95-composition/target-selection/SDK28-CHECKPOINT.md`
for exact provenance, corrected test-harness attempts and remaining limits.
