// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Buffers.Binary;
using System.IO;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;
using System.Text;

namespace System.Diagnostics
{
    internal static class LegacyVersionResourceReader
    {
        internal static byte[]? Read(string fileName, ushort language)
        {
            try
            {
                using FileStream stream = File.OpenRead(fileName);
                using PEReader pe = new(stream);
                DirectoryEntry directory = pe.PEHeaders.PEHeader?.ResourceTableDirectory ?? default;
                if (directory.RelativeVirtualAddress <= 0 || directory.Size < 16)
                {
                    return null;
                }
                BlobReader reader = pe.GetSectionData(directory.RelativeVirtualAddress).GetReader(0, directory.Size);
                if (!FindEntry(reader, 0, 16, out int type) || type >= 0 ||
                    !FindEntry(reader, type & int.MaxValue, 1, out int name) || name >= 0)
                {
                    return null;
                }
                int languages = name & int.MaxValue;
                if ((!FindEntry(reader, languages, 0, out int entry) &&
                    !FindEntry(reader, languages, language, out entry) &&
                    !FindEntry(reader, languages, 0x0409, out entry) &&
                    !FindEntry(reader, languages, null, out entry)) || entry < 0)
                {
                    return null;
                }
                reader.Offset = entry;
                int rva = reader.ReadInt32();
                int size = reader.ReadInt32();
                // VERSIONINFO block lengths are 16-bit. Bound allocation before
                // reading, and validate the entire tree before native queries.
                if (rva <= 0 || size < 6 || size > ushort.MaxValue)
                {
                    return null;
                }
                byte[] data = pe.GetSectionData(rva).GetReader(0, size).ReadBytes(size);
                return IsValid(data) ? data : null;
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException or
                BadImageFormatException or ArgumentOutOfRangeException or OverflowException)
            {
                return null;
            }
        }

        private static bool FindEntry(BlobReader reader, int offset, int? id, out int target)
        {
            target = 0;
            if (offset < 0 || offset > reader.Length - 16)
            {
                return false;
            }
            reader.Offset = offset + 12;
            int count = reader.ReadUInt16() + reader.ReadUInt16();
            if (count > reader.RemainingBytes / 8)
            {
                return false;
            }
            for (int i = 0; i < count; ++i)
            {
                int name = reader.ReadInt32();
                int value = reader.ReadInt32();
                if (name >= 0 && (id is null || name == id))
                {
                    target = value;
                    return true;
                }
            }
            return false;
        }

        internal static bool IsValid(ReadOnlySpan<byte> data) => ValidateBlock(data, 0, data.Length, BlockKind.Root);

        // Raw PE resource blocks are not GetFileVersionInfo's opaque buffer and
        // must never be passed to VerQueryValue. Offsets refer to validated data.
        internal static bool TryQuery(ReadOnlySpan<byte> data, string path, out int offset)
        {
            offset = 0;
            if (!IsValid(data))
            {
                return false;
            }
            int block = 0;
            foreach (string key in path.Split('\\', StringSplitOptions.RemoveEmptyEntries))
            {
                int end = block + BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(block));
                int value = ValueOffset(data, block);
                int bytes = BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(block + 2)) *
                    (BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(block + 4)) == 1 ? 2 : 1);
                bool found = false;
                for (int child = (value + bytes + 3) & ~3; child <= end - 6;)
                {
                    int keyEnd = child + 6;
                    while (BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(keyEnd)) != 0)
                    {
                        keyEnd += 2;
                    }
                    if (key.Equals(Encoding.Unicode.GetString(data.Slice(child + 6, keyEnd - child - 6)), StringComparison.OrdinalIgnoreCase))
                    {
                        block = child;
                        found = true;
                        break;
                    }
                    child = (child + BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(child)) + 3) & ~3;
                }
                if (!found)
                {
                    return false;
                }
            }
            if (BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(block + 2)) == 0)
            {
                return false;
            }
            offset = ValueOffset(data, block);
            return true;
        }

        private static int ValueOffset(ReadOnlySpan<byte> data, int block)
        {
            int end = block + 6;
            while (BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(end)) != 0)
            {
                end += 2;
            }
            return (end + 5) & ~3;
        }

        private enum BlockKind
        {
            Invalid,
            Root,
            RootChild,
            StringInfo,
            StringTable,
            StringValue,
            VarInfo,
            Translation
        }

        private static bool ValidateBlock(ReadOnlySpan<byte> data, int start, int limit, BlockKind kind)
        {
            if (kind == BlockKind.Invalid || limit - start < 6)
            {
                return false;
            }
            int length = BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(start));
            int valueLength = BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(start + 2));
            int type = BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(start + 4));
            if (length < 6 || length > limit - start || type > 1)
            {
                return false;
            }
            int end = start + length;
            int keyEnd = start + 6;
            while (keyEnd <= end - 2 && BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(keyEnd)) != 0)
            {
                keyEnd += 2;
            }
            if (keyEnd > end - 2)
            {
                return false;
            }
            ReadOnlySpan<char> key = Encoding.Unicode.GetString(data.Slice(start + 6, keyEnd - start - 6)).AsSpan();
            int valueStart = (keyEnd + 5) & ~3;
            int valueBytes = valueLength * (type == 1 ? 2 : 1);
            if (valueBytes != 0 && valueBytes > end - valueStart)
            {
                return false;
            }
            if (kind == BlockKind.RootChild)
            {
                kind = key.Equals("StringFileInfo", StringComparison.OrdinalIgnoreCase) ? BlockKind.StringInfo :
                    key.Equals("VarFileInfo", StringComparison.OrdinalIgnoreCase) ? BlockKind.VarInfo : BlockKind.Invalid;
            }
            if (kind == BlockKind.Invalid ||
                ((kind == BlockKind.StringInfo || kind == BlockKind.StringTable || kind == BlockKind.VarInfo) && valueLength != 0))
            {
                return false;
            }
            if (kind == BlockKind.StringTable)
            {
                if (key.Length != 8)
                {
                    return false;
                }
                foreach (char c in key)
                {
                    if (!char.IsAsciiHexDigit(c))
                    {
                        return false;
                    }
                }
            }
            if (kind == BlockKind.Root && (!key.SequenceEqual("VS_VERSION_INFO") || type != 0 || valueBytes != 52 ||
                BinaryPrimitives.ReadUInt32LittleEndian(data.Slice(valueStart)) != 0xFEEF04BD))
            {
                return false;
            }
            // String table values are consumed as NUL-terminated UTF-16 by the
            // caller. Translation is read as at least two 16-bit words.
            if (kind == BlockKind.StringValue && (type != 1 || valueStart > data.Length - 2 ||
                (valueBytes == 0 ? BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(valueStart)) != 0 :
                    BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(valueStart + valueBytes - 2)) != 0)))
            {
                return false;
            }
            if (kind == BlockKind.Translation && (!key.Equals("Translation", StringComparison.OrdinalIgnoreCase) || type != 0 || valueBytes < 4))
            {
                return false;
            }
            BlockKind childKind = kind switch
            {
                BlockKind.Root => BlockKind.RootChild,
                BlockKind.StringInfo => BlockKind.StringTable,
                BlockKind.StringTable => BlockKind.StringValue,
                BlockKind.VarInfo => BlockKind.Translation,
                _ => BlockKind.Invalid
            };
            for (int child = (valueStart + valueBytes + 3) & ~3; child < end;)
            {
                if (end - child < 6)
                {
                    return data.Slice(child, end - child).IndexOfAnyExcept((byte)0) < 0;
                }
                if (!ValidateBlock(data, child, end, childKind))
                {
                    return false;
                }
                child = (child + BinaryPrimitives.ReadUInt16LittleEndian(data.Slice(child)) + 3) & ~3;
            }
            return true;
        }
    }
}
