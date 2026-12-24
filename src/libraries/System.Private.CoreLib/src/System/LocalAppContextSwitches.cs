// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Diagnostics.CodeAnalysis;
using System.Runtime.CompilerServices;

namespace System
{
    internal static partial class LocalAppContextSwitches
    {
        private static int s_useLegacyWindowsCompatibility;
        [FeatureSwitchDefinition("System.Runtime.UseLegacyWindowsCompatibility")]
        internal static bool UseLegacyWindowsCompatibility =>
            GetCachedSwitchValue("System.Runtime.UseLegacyWindowsCompatibility", ref s_useLegacyWindowsCompatibility);

        // Keep the OS check outside the feature-switch getter: a trimmed legacy
        // application must retain native functionality when run on newer Windows.
        internal static bool IsLegacyWindowsPlatform =>
            OperatingSystem.IsWindows() && UseLegacyWindowsCompatibility && !IsWindowsVersionAtLeast(6);

        internal static bool IsLegacyWindows9xPlatform =>
            OperatingSystem.IsWindows() && UseLegacyWindowsCompatibility && !IsWindowsVersionAtLeast(0);

        internal static bool IsWindowsVersionAtLeast(int major, int minor = 0)
        {
#if TARGET_WINDOWS
            int version = s_windowsVersion;
            if (version == 0)
            {
                // Tracing and generic GCHandle callbacks can arrive during type
                // initialization. Do not allocate Environment.OSVersion here:
                // its initialization can reenter those same tracing paths.
                if (Interop.NtDll.RtlGetVersionEx(out Interop.NtDll.RTL_OSVERSIONINFOEX info) != 0)
                {
                    throw new InvalidOperationException(SR.InvalidOperation_GetVersion);
                }
                version = info.dwPlatformId == (uint)PlatformID.Win32Windows ? -1 :
                    (int)((info.dwMajorVersion << 16) | info.dwMinorVersion);
                s_windowsVersion = version;
            }
            return version >= (major << 16 | minor);
#else
            return false;
#endif
        }

#if TARGET_WINDOWS
        private static int s_windowsVersion;
#endif

        private static int s_enableUnsafeUTF7Encoding;
        [FeatureSwitchDefinition("System.Text.Encoding.EnableUnsafeUTF7Encoding")]
        public static bool EnableUnsafeUTF7Encoding
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("System.Text.Encoding.EnableUnsafeUTF7Encoding", ref s_enableUnsafeUTF7Encoding);
        }

        private static int s_enforceJapaneseEraYearRanges;
        public static bool EnforceJapaneseEraYearRanges
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Globalization.EnforceJapaneseEraYearRanges", ref s_enforceJapaneseEraYearRanges);
        }

        private static int s_formatJapaneseFirstYearAsANumber;
        public static bool FormatJapaneseFirstYearAsANumber
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Globalization.FormatJapaneseFirstYearAsANumber", ref s_formatJapaneseFirstYearAsANumber);
        }
        private static int s_enforceLegacyJapaneseDateParsing;
        public static bool EnforceLegacyJapaneseDateParsing
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Globalization.EnforceLegacyJapaneseDateParsing", ref s_enforceLegacyJapaneseDateParsing);
        }

        private static int s_preserveEventListenerObjectIdentity;
        public static bool PreserveEventListenerObjectIdentity
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Diagnostics.EventSource.PreserveEventListenerObjectIdentity", ref s_preserveEventListenerObjectIdentity);
        }

        private static int s_forceEmitInvoke;
        public static bool ForceEmitInvoke
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Reflection.ForceEmitInvoke", ref s_forceEmitInvoke);
        }

        private static int s_forceInterpretedInvoke;
        public static bool ForceInterpretedInvoke
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Reflection.ForceInterpretedInvoke", ref s_forceInterpretedInvoke);
        }

        private static int s_serializationGuard;
        public static bool SerializationGuard
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetCachedSwitchValue("Switch.System.Runtime.Serialization.SerializationGuard", ref s_serializationGuard, defaultValue: true);
        }

        private static int s_showILOffset;
        private static bool GetDefaultShowILOffsetSetting()
        {
            if (s_showILOffset < 0) return false;
            if (s_showILOffset > 0) return true;

            // Disabled by default.
            bool isSwitchEnabled = AppContextConfigHelper.GetBooleanConfig("Switch.System.Diagnostics.StackTrace.ShowILOffsets", false);
            s_showILOffset = isSwitchEnabled ? 1 : -1;

            return isSwitchEnabled;
        }

        public static bool ShowILOffsets
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            get => GetDefaultShowILOffsetSetting();
        }
    }
}
