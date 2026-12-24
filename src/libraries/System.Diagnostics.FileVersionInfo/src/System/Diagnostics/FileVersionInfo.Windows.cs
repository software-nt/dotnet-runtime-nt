// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;

namespace System.Diagnostics
{
    public sealed partial class FileVersionInfo
    {
        private static bool UseLegacyVersionApi => !OperatingSystem.IsWindowsVersionAtLeast(6);

        private static bool UseAnsiVersionApi => Environment.OSVersion.Platform == PlatformID.Win32Windows;

        private FileVersionInfo(string fileName)
        {
            _fileName = fileName;

            uint infoSize;
            // SAFETY: To be audited
            unsafe
            {
                infoSize = UseLegacyVersionApi
                    ? LegacyVersion.GetSize(fileName)
                    : Interop.Version.GetFileVersionInfoSizeEx(Interop.Version.FileVersionInfoType.FILE_VER_GET_LOCALISED, _fileName, out _);
            }
            byte[]? resource = null;
            if (infoSize == 0 && UseLegacyVersionApi && !UseAnsiVersionApi &&
                (fileName.Length >= 260 || fileName.StartsWith(@"\\?\", StringComparison.Ordinal)))
            {
                // Pre-Vista version APIs cannot read long paths, including NT
                // prefixes. Read a validated PE resource without loading code.
                resource = LegacyVersionResourceReader.Read(fileName, LegacyVersion.ThreadLanguage);
                infoSize = (uint)(resource?.Length ?? 0);
            }
            if (infoSize != 0)
            {
                void* memPtr = NativeMemory.Alloc(infoSize);
                try
                {
                    // SAFETY: To be audited
                    unsafe
                    {
                        bool read;
                        if (resource is not null)
                        {
                            resource.AsSpan().CopyTo(new Span<byte>(memPtr, resource.Length));
                            read = true;
                        }
                        else
                        {
                            read = UseLegacyVersionApi
                                ? LegacyVersion.Read(fileName, infoSize, memPtr)
                                : Interop.Version.GetFileVersionInfoEx(
                                    Interop.Version.FileVersionInfoType.FILE_VER_GET_LOCALISED | Interop.Version.FileVersionInfoType.FILE_VER_GET_NEUTRAL,
                                    _fileName,
                                    0U,
                                    infoSize,
                                    memPtr);
                        }
                        if (read)
                        {
                            // Some dlls might not contain correct codepage information, in which case the lookup will fail. Explorer will take
                            // a few shots in dark. We'll simulate similar behavior by falling back to the following lang-codepages.
                            var info = new VersionInfoData(memPtr, resource?.Length ?? 0);
                            uint lcp = GetLanguageAndCodePage(info);
                            _ = GetVersionInfoForCodePage(info, lcp.ToString("X8")) ||
                                (lcp != 0x040904B0 && GetVersionInfoForCodePage(info, "040904B0")) || // US English + CP_UNICODE
                                (lcp != 0x040904E4 && GetVersionInfoForCodePage(info, "040904E4")) || // US English + CP_USASCII
                                (lcp != 0x04090000 && GetVersionInfoForCodePage(info, "04090000"));   // US English + unknown codepage
                        }
                    }
                }
                finally
                {
                    NativeMemory.Free(memPtr);
                }
            }
        }

        private readonly struct VersionInfoData
        {
            internal readonly void* Buffer;
            internal readonly int RawResourceLength;

            internal VersionInfoData(void* buffer, int rawResourceLength)
            {
                Buffer = buffer;
                RawResourceLength = rawResourceLength;
            }
        }

        private static unsafe bool QueryVersionValue(VersionInfoData buffer, string name, out void* value)
        {
            // SAFETY: To be audited
            unsafe
            {
                if (buffer.RawResourceLength != 0)
                {
                    // VerQueryValue requires GetFileVersionInfo's opaque buffer,
                    // not raw resource bytes. Query the validated PE tree ourselves.
                    bool found = LegacyVersionResourceReader.TryQuery(
                        new ReadOnlySpan<byte>(buffer.Buffer, buffer.RawResourceLength), name, out int offset);
                    value = found ? (byte*)buffer.Buffer + offset : null;
                    return found;
                }
                return UseLegacyVersionApi
                    ? LegacyVersion.Query(buffer.Buffer, name, out value)
                    : Interop.Version.VerQueryValue(buffer.Buffer, name, out value, out _);
            }
        }

        private static unsafe Interop.Version.VS_FIXEDFILEINFO GetFixedFileInfo(VersionInfoData memPtr)
        {
            // SAFETY: To be audited
            unsafe
            {
                if (QueryVersionValue(memPtr, "\\", out void* memRef))
                {
                    return *(Interop.Version.VS_FIXEDFILEINFO*)memRef;
                }
            }

            return default;
        }

        private static unsafe string GetFileVersionLanguage(VersionInfoData memPtr)
        {
            uint langid;
            // SAFETY: To be audited
            unsafe
            {
                langid = GetLanguageAndCodePage(memPtr) >> 16;
            }

            const int MaxLength = 256;
            if (UseAnsiVersionApi)
            {
                return LegacyVersion.GetAnsiLanguageName(langid);
            }

            char* lang = stackalloc char[MaxLength];
            // SAFETY: To be audited
            unsafe
            {
                int charsWritten = Interop.Kernel32.VerLanguageName(langid, lang, MaxLength);
                return new string(lang, 0, charsWritten);
            }
        }

        private static unsafe string GetFileVersionString(VersionInfoData memPtr, string name)
        {
            // SAFETY: To be audited
            unsafe
            {
                if (QueryVersionValue(memPtr, name, out void* memRef) &&
                    memRef is not null)
                {
                    return UseAnsiVersionApi
                        ? AnsiStringMarshaller.ConvertToManaged((byte*)memRef)!
                        : Marshal.PtrToStringUni((IntPtr)memRef)!;
                }
            }

            return string.Empty;
        }

        private static unsafe uint GetLanguageAndCodePage(VersionInfoData memPtr)
        {
            // SAFETY: To be audited
            unsafe
            {
                if (QueryVersionValue(memPtr, "\\VarFileInfo\\Translation", out void* memRef))
                {
                    return
                        (uint)((*(ushort*)memRef << 16) +
                        *((ushort*)memRef + 1));
                }
            }

            return 0x040904E4; // US English + CP_USASCII
        }

        //
        // This function tries to find version information for a specific codepage.
        // Returns true when version information is found.
        //
        private unsafe bool GetVersionInfoForCodePage(VersionInfoData memIntPtr, string codepage)
        {
            Span<char> stackBuffer = stackalloc char[256];


            Interop.Version.VS_FIXEDFILEINFO ffi;
            // SAFETY: To be audited
            unsafe
            {
                _companyName = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\CompanyName"));
                _fileDescription = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\FileDescription"));
                _fileVersion = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\FileVersion"));
                _internalName = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\InternalName"));
                _legalCopyright = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\LegalCopyright"));
                _originalFilename = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\OriginalFilename"));
                _productName = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\ProductName"));
                _productVersion = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\ProductVersion"));
                _comments = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\Comments"));
                _legalTrademarks = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\LegalTrademarks"));
                _privateBuild = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\PrivateBuild"));
                _specialBuild = GetFileVersionString(memIntPtr, string.Create(null, stackBuffer, $"\\\\StringFileInfo\\\\{codepage}\\\\SpecialBuild"));

                _language = GetFileVersionLanguage(memIntPtr);
                ffi = GetFixedFileInfo(memIntPtr);
            }
            _fileMajor = (int)HIWORD(ffi.dwFileVersionMS);
            _fileMinor = (int)LOWORD(ffi.dwFileVersionMS);
            _fileBuild = (int)HIWORD(ffi.dwFileVersionLS);
            _filePrivate = (int)LOWORD(ffi.dwFileVersionLS);
            _productMajor = (int)HIWORD(ffi.dwProductVersionMS);
            _productMinor = (int)LOWORD(ffi.dwProductVersionMS);
            _productBuild = (int)HIWORD(ffi.dwProductVersionLS);
            _productPrivate = (int)LOWORD(ffi.dwProductVersionLS);

            _isDebug = (ffi.dwFileFlags & Interop.Version.FileVersionInfo.VS_FF_DEBUG) != 0;
            _isPatched = (ffi.dwFileFlags & Interop.Version.FileVersionInfo.VS_FF_PATCHED) != 0;
            _isPrivateBuild = (ffi.dwFileFlags & Interop.Version.FileVersionInfo.VS_FF_PRIVATEBUILD) != 0;
            _isPreRelease = (ffi.dwFileFlags & Interop.Version.FileVersionInfo.VS_FF_PRERELEASE) != 0;
            _isSpecialBuild = (ffi.dwFileFlags & Interop.Version.FileVersionInfo.VS_FF_SPECIALBUILD) != 0;

            // fileVersion is chosen based on best guess. Other fields can be used if appropriate.
            return (_fileVersion != string.Empty);
        }

        private static class LegacyVersion
        {
            // The Ex functions require Vista. The old loaders also lack LOAD_LIBRARY_SEARCH_SYSTEM32,
            // so load the library by its system path and retain it for the lifetime of these exports.
            private static readonly IntPtr s_library = NativeLibrary.Load(Path.Combine(Environment.SystemDirectory, Interop.Libraries.Version));

            // Win9x exports stubs for the Unicode version APIs. Pre-Vista NT has working Unicode exports.
            private static readonly string s_suffix = UseAnsiVersionApi ? "A" : "W";
            private static readonly delegate* unmanaged[Stdcall]<void*, uint*, uint> s_getSize =
                (delegate* unmanaged[Stdcall]<void*, uint*, uint>)NativeLibrary.GetExport(s_library, "GetFileVersionInfoSize" + s_suffix);
            private static readonly delegate* unmanaged[Stdcall]<void*, uint, uint, void*, int> s_read =
                (delegate* unmanaged[Stdcall]<void*, uint, uint, void*, int>)NativeLibrary.GetExport(s_library, "GetFileVersionInfo" + s_suffix);
            private static readonly delegate* unmanaged[Stdcall]<void*, void*, void**, uint*, int> s_query =
                (delegate* unmanaged[Stdcall]<void*, void*, void**, uint*, int>)NativeLibrary.GetExport(s_library, "VerQueryValue" + s_suffix);

            private static readonly IntPtr s_kernel = NativeLibrary.Load(Path.Combine(Environment.SystemDirectory, Interop.Libraries.Kernel32));
            private static readonly delegate* unmanaged[Stdcall]<uint> s_threadLocale =
                (delegate* unmanaged[Stdcall]<uint>)NativeLibrary.GetExport(s_kernel, "GetThreadLocale");

            internal static ushort ThreadLanguage
            {
                get
                {
                    unsafe
                    {
                        return (ushort)s_threadLocale();
                    }
                }
            }

            internal static uint GetSize(string fileName)
            {
                // SAFETY: To be audited
                unsafe
                {
                    uint ignoredHandle;
                    if (!UseAnsiVersionApi)
                    {
                        fixed (char* path = fileName)
                        {
                            return s_getSize(path, &ignoredHandle);
                        }
                    }

                    byte* ansiPath = AnsiStringMarshaller.ConvertToUnmanaged(fileName);
                    try
                    {
                        return s_getSize(ansiPath, &ignoredHandle);
                    }
                    finally
                    {
                        AnsiStringMarshaller.Free(ansiPath);
                    }
                }
            }

            internal static bool Read(string fileName, uint size, void* buffer)
            {
                // SAFETY: To be audited
                unsafe
                {
                    if (!UseAnsiVersionApi)
                    {
                        fixed (char* path = fileName)
                        {
                            return s_read(path, 0, size, buffer) != 0;
                        }
                    }

                    byte* ansiPath = AnsiStringMarshaller.ConvertToUnmanaged(fileName);
                    try
                    {
                        return s_read(ansiPath, 0, size, buffer) != 0;
                    }
                    finally
                    {
                        AnsiStringMarshaller.Free(ansiPath);
                    }
                }
            }

            internal static bool Query(void* buffer, string name, out void* value)
            {
                // SAFETY: To be audited
                unsafe
                {
                    uint length;
                    fixed (void** result = &value)
                    {
                        if (!UseAnsiVersionApi)
                        {
                            fixed (char* key = name)
                            {
                                return s_query(buffer, key, result, &length) != 0;
                            }
                        }

                        byte* ansiKey = AnsiStringMarshaller.ConvertToUnmanaged(name);
                        try
                        {
                            return s_query(buffer, ansiKey, result, &length) != 0;
                        }
                        finally
                        {
                            AnsiStringMarshaller.Free(ansiKey);
                        }
                    }
                }
            }

            internal static string GetAnsiLanguageName(uint languageId)
            {
                // SAFETY: To be audited
                unsafe
                {
                    var getName = (delegate* unmanaged[Stdcall]<uint, byte*, uint, uint>)NativeLibrary.GetExport(s_library, "VerLanguageNameA");
                    const int MaxLength = 256;
                    byte* name = stackalloc byte[MaxLength];
                    uint length = getName(languageId, name, MaxLength);
                    return Marshal.PtrToStringAnsi((IntPtr)name, (int)length);
                }
            }
        }

        private static uint HIWORD(uint dword) => (dword >> 16) & 0xffff;

        private static uint LOWORD(uint dword) => dword & 0xffff;
    }
}
