// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Buffers;
using System.Diagnostics;

namespace System.Security.Cryptography
{
    internal sealed partial class SHAManagedHashProvider
    {
        // Compiler and package checksums are public data. Keep memory bounded on
        // legacy Windows instead of retaining complete source files or archives.
        internal static HashProvider CreateIncremental(string hashAlgorithmId) => new LegacyIncrementalHashProvider(hashAlgorithmId);

        private sealed class LegacyIncrementalHashProvider : HashProvider
        {
            private readonly SHAManagedImplementationBase _implementation;
            private readonly int _hashSizeInBytes;
            private ConcurrencyBlock _block;

            internal LegacyIncrementalHashProvider(string hashAlgorithmId)
            {
                (_implementation, _hashSizeInBytes) = CreateFromHashAlgorithmId(hashAlgorithmId);
                _implementation.Initialize();
            }

            private LegacyIncrementalHashProvider(SHAManagedImplementationBase implementation, int hashSizeInBytes)
            {
                _implementation = implementation;
                _hashSizeInBytes = hashSizeInBytes;
            }

            public override HashProvider Clone()
            {
                using ConcurrencyBlock.Scope scope = ConcurrencyBlock.Enter(ref _block);
                return new LegacyIncrementalHashProvider(_implementation.Clone(), _hashSizeInBytes);
            }

            public override void AppendHashData(ReadOnlySpan<byte> data)
            {
                using ConcurrencyBlock.Scope scope = ConcurrencyBlock.Enter(ref _block);
                if (data.IsEmpty)
                {
                    return;
                }

                byte[] scratch = ArrayPool<byte>.Shared.Rent(Math.Min(data.Length, 4096));
                try
                {
                    while (!data.IsEmpty)
                    {
                        int count = Math.Min(data.Length, scratch.Length);
                        data.Slice(0, count).CopyTo(scratch);
                        _implementation.HashCore(scratch, 0, count);
                        data = data.Slice(count);
                    }
                }
                finally
                {
                    ArrayPool<byte>.Shared.Return(scratch, clearArray: true);
                }
            }

            public override int GetCurrentHash(Span<byte> destination)
            {
                using ConcurrencyBlock.Scope scope = ConcurrencyBlock.Enter(ref _block);
                Debug.Assert(destination.Length >= _hashSizeInBytes);
                _implementation.Clone().HashFinal().CopyTo(destination);
                return _hashSizeInBytes;
            }

            public override int FinalizeHashAndReset(Span<byte> destination)
            {
                using ConcurrencyBlock.Scope scope = ConcurrencyBlock.Enter(ref _block);
                Debug.Assert(destination.Length >= _hashSizeInBytes);
                _implementation.Clone().HashFinal().CopyTo(destination);
                _implementation.Initialize();
                return _hashSizeInBytes;
            }

            public override int HashSizeInBytes => _hashSizeInBytes;

            public override void Reset()
            {
                using ConcurrencyBlock.Scope scope = ConcurrencyBlock.Enter(ref _block);
                _implementation.Initialize();
            }

            public override void Dispose(bool disposing) => Reset();
        }
    }
}
