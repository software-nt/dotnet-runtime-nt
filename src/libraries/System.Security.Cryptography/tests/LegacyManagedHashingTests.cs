// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.IO;
using Xunit;

namespace System.Security.Cryptography.Tests
{
    public class LegacyManagedHashingTests
    {
        public static bool IsEnabled => OperatingSystem.IsWindows() &&
            AppContext.TryGetSwitch("System.Security.Cryptography.UseLegacyManagedHashing", out bool enabled) && enabled;

        [ConditionalTheory(nameof(IsEnabled))]
        [InlineData("SHA1", "34aa973cd4c4daa4f61eeb2bdbad27316534016f")]
        [InlineData("SHA256", "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0")]
        [InlineData("SHA384", "9d0e1809716474cb086e834e310a4a1ced149e9c00f248527972cec5704c2a5b07b8b3dc38ecc4ebae97ddd87f3d8985")]
        [InlineData("SHA512", "e718483d0ce769644e2e42c7bc15b4638e1f98b13b2044285632a803afa973ebde0ff244877ea60a4cb0432ce577c31beb009c5c2c49aa2e4eadb217ad8cc09b")]
        public void HashDataStreamDoesNotBufferTheWholeInput(string algorithm, string expected)
        {
            byte[] input = new byte[1_000_000];
            Array.Fill(input, (byte)'a');
            using var source = new MemoryStream(input, writable: false);

            long before = GC.GetAllocatedBytesForCurrentThread();
            byte[] hash = algorithm switch
            {
                "SHA1" => SHA1.HashData(source),
                "SHA256" => SHA256.HashData(source),
                "SHA384" => SHA384.HashData(source),
                "SHA512" => SHA512.HashData(source),
                _ => throw new ArgumentException(nameof(algorithm)),
            };
            long allocated = GC.GetAllocatedBytesForCurrentThread() - before;

            Assert.Equal(expected, Convert.ToHexStringLower(hash));
            Assert.InRange(allocated, 0, 128 * 1024);
        }
    }
}
