// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Buffers.Binary;
using System.IO;
using System.Text;
using Xunit;

namespace System.Diagnostics.Tests
{
    public partial class FileVersionInfoTest
    {
        [Theory]
        [InlineData(NativeConsoleAppFileName)]
        [InlineData(NativeLibraryFileName)]
        [InlineData(SecondNativeLibraryFileName)]
        public void LegacyResourceReader_ReadsNativeVersion(string name)
        {
            VerifyResourceVersion(Path.GetFullPath(name));
        }

        [Fact]
        public void LegacyResourceReader_ReadsManagedVersion()
        {
            VerifyResourceVersion(WriteTestAssemblyToFile());
        }

        private static void VerifyResourceVersion(string path)
        {
            byte[] data = Assert.IsType<byte[]>(LegacyVersionResourceReader.Read(path, 0x0409));
            Assert.True(LegacyVersionResourceReader.IsValid(data));
            FileVersionInfo expected = FileVersionInfo.GetVersionInfo(path);
            // The validated VS_VERSION_INFO key and alignment put the fixed
            // version block at offset 40, followed by two version DWORDs.
            uint majorMinor = BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(48));
            uint buildRevision = BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(52));
            Assert.Equal(expected.FileMajorPart, (int)(majorMinor >> 16));
            Assert.Equal(expected.FileMinorPart, (int)(majorMinor & 0xffff));
            Assert.Equal(expected.FileBuildPart, (int)(buildRevision >> 16));
            Assert.Equal(expected.FilePrivatePart, (int)(buildRevision & 0xffff));

            Assert.True(LegacyVersionResourceReader.TryQuery(data, @"\", out int fixedOffset));
            Assert.Equal(40, fixedOffset);
            Assert.True(LegacyVersionResourceReader.TryQuery(data, @"\VarFileInfo\Translation", out int translation));
            string codePage = BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(translation)).ToString("X4") +
                BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(translation + 2)).ToString("X4");
            foreach ((string key, string? value) in new[]
            {
                ("FileVersion", expected.FileVersion), ("ProductVersion", expected.ProductVersion),
                ("CompanyName", expected.CompanyName), ("FileDescription", expected.FileDescription),
                ("OriginalFilename", expected.OriginalFilename), ("InternalName", expected.InternalName)
            })
            {
                string actual = string.Empty;
                if (LegacyVersionResourceReader.TryQuery(data, $@"\\stringfileinfo\\{codePage}\\{key.ToUpperInvariant()}", out int offset))
                {
                    int end = offset;
                    while (BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(end)) != 0)
                    {
                        end += 2;
                    }
                    actual = Encoding.Unicode.GetString(data.AsSpan(offset, end - offset));
                }
                Assert.Equal(value ?? string.Empty, actual);
            }
            Assert.False(LegacyVersionResourceReader.TryQuery(data, @"\StringFileInfo\00000000\Missing", out _));
            Assert.False(LegacyVersionResourceReader.TryQuery(data, @"\Missing", out _));
        }

        [Theory]
        [InlineData(false)]
        [InlineData(true)]
        public void FileVersionInfo_LongPath_MatchesShortPath(bool extendedPrefix)
        {
            string source = Path.GetFullPath(NativeConsoleAppFileName);
            string directory = Path.Combine(TestDirectory, new string('a', 120), new string('b', 120));
            Directory.CreateDirectory(directory);
            string path = Path.Combine(directory, "version-\u00e9-\u03bb\u96ea.dll");
            Assert.True(path.Length >= 260);
            File.Copy(source, path);
            if (extendedPrefix)
            {
                path = @"\\?\" + Path.GetFullPath(path);
            }
            FileVersionInfo expected = FileVersionInfo.GetVersionInfo(source);
            FileVersionInfo actual = FileVersionInfo.GetVersionInfo(path);
            Assert.Equal(path, actual.FileName);
            Assert.Equal(expected.FileVersion, actual.FileVersion);
            Assert.Equal(expected.ProductVersion, actual.ProductVersion);
            Assert.Equal(expected.CompanyName, actual.CompanyName);
            Assert.Equal(expected.FileDescription, actual.FileDescription);
            Assert.Equal(expected.Language, actual.Language);
        }

        [Fact]
        public void LegacyResourceReader_RejectsMissingAndNonPeFiles()
        {
            string path = GetTestFilePath();
            Assert.Null(LegacyVersionResourceReader.Read(path, 0x0409));
            File.WriteAllText(path, "not a PE image");
            Assert.Null(LegacyVersionResourceReader.Read(path, 0x0409));
        }

        [Fact]
        public void LegacyResourceReader_RejectsInvalidPeResourceDirectory()
        {
            byte[] image = File.ReadAllBytes(Path.GetFullPath(NativeConsoleAppFileName));
            int pe = BinaryPrimitives.ReadInt32LittleEndian(image.AsSpan(0x3c));
            int optional = pe + 24;
            int directories = optional + (BinaryPrimitives.ReadUInt16LittleEndian(image.AsSpan(optional)) == 0x10b ? 96 : 112);
            BinaryPrimitives.WriteInt32LittleEndian(image.AsSpan(directories + 16), int.MaxValue);
            string path = GetTestFilePath();
            File.WriteAllBytes(path, image);
            Assert.Null(LegacyVersionResourceReader.Read(path, 0x0409));
        }

        [Fact]
        public void LegacyResourceReader_RejectsTruncatedAndInvalidBlocks()
        {
            byte[] data = Assert.IsType<byte[]>(LegacyVersionResourceReader.Read(Path.GetFullPath(NativeConsoleAppFileName), 0x0409));
            int length = BinaryPrimitives.ReadUInt16LittleEndian(data);
            for (int i = 0; i < length; ++i)
            {
                Assert.False(LegacyVersionResourceReader.IsValid(data.AsSpan(0, i)));
                Assert.False(LegacyVersionResourceReader.TryQuery(data.AsSpan(0, i), @"\", out _));
            }
            byte[] invalid = (byte[])data.Clone();
            BinaryPrimitives.WriteUInt16LittleEndian(invalid, ushort.MaxValue);
            Assert.False(LegacyVersionResourceReader.IsValid(invalid));
            invalid = (byte[])data.Clone();
            BinaryPrimitives.WriteUInt32LittleEndian(invalid.AsSpan(40), 0);
            Assert.False(LegacyVersionResourceReader.IsValid(invalid));
            // Individual corruptions may preserve a valid resource, but must
            // never escape the bounded managed validation as an exception.
            for (int i = 0; i < data.Length; ++i)
            {
                invalid = (byte[])data.Clone();
                invalid[i] ^= 0xff;
                _ = LegacyVersionResourceReader.IsValid(invalid);
                _ = LegacyVersionResourceReader.TryQuery(invalid, @"\StringFileInfo\040904B0\FileVersion", out _);
            }
        }
    }
}
