using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Translator.Core.IO;
using Translator.Core.Parsing.Rel;

namespace Translator.Core.Parsing.Rso;

/// <summary>
/// An RSO module: the Wii SDK's relocatable code, loaded into the heap at run time and linked by
/// name against the executable (whose exports a <c>.sel</c> file lists, see <see cref="SelFile"/>)
/// and against other modules. Layout and relocation format follow wiikit's <c>rso.py</c>
/// (vs-sr-dev/wiikit, MIT).
/// <code>
///   0x00  next, prev                    the loaded list (0 on disc)
///   0x08  section count, section table  (offset, size) pairs; offset 0 = none or bss
///   0x10  name offset, name size        the module's name (not NUL-terminated)
///   0x18  version
///   0x1C  bss size
///   0x20  prolog, epilog, unresolved, bss section indices (u8 each)
///   0x24  prolog, epilog, unresolved    offsets in their sections
///   0x30  internal relocations          offset, length (bytes)
///   0x38  external relocations          offset, length
///   0x40  exports                       table offset, length, names offset
///   0x4C  imports                       table offset, length, names offset
/// </code>
/// A relocation is (offset from the file's start, symbol &lt;&lt; 8 | ELF PPC type, addend); the
/// symbol is a section index for internal relocations and an import index for external ones.
/// The code sections are the ones the prolog, epilog and unresolved functions live in: the
/// executable bit of the section table is not set in the modules seen so far.
/// </summary>
public sealed class RsoFile
{
    private RsoFile(
        byte[] raw,
        string name,
        uint bssSize,
        IReadOnlyList<RelSection> sections,
        IReadOnlyList<RsoRelocation> internalRelocations,
        IReadOnlyList<RsoRelocation> externalRelocations,
        IReadOnlyList<RsoSymbol> exports,
        IReadOnlyList<string> imports,
        (int Section, uint Offset) prolog)
    {
        Raw = raw;
        Name = name;
        BssSize = bssSize;
        Sections = sections;
        InternalRelocations = internalRelocations;
        ExternalRelocations = externalRelocations;
        Exports = exports;
        Imports = imports;
        Prolog = prolog;
    }

    public byte[] Raw { get; }
    public uint FileSize => (uint)Raw.Length;
    public string Name { get; }
    public uint BssSize { get; }

    /// <summary>Sections by index; a section's <see cref="RelSection.FileOffset"/> is 0 when it has no bytes in the file.</summary>
    public IReadOnlyList<RelSection> Sections { get; }
    public IReadOnlyList<RsoRelocation> InternalRelocations { get; }
    public IReadOnlyList<RsoRelocation> ExternalRelocations { get; }
    public IReadOnlyList<RsoSymbol> Exports { get; }
    public IReadOnlyList<string> Imports { get; }
    public (int Section, uint Offset) Prolog { get; }

    public static RsoFile Load(string path) => Parse(TrackedFs.ReadAllBytes(path));

    public static RsoFile Parse(byte[] raw)
    {
        if (raw.Length < 0x58)
        {
            throw new InvalidDataException("RSO header is truncated");
        }

        uint U32(uint offset) => ReadUInt32(raw, offset);
        var sectionCount = U32(0x08);
        var sectionTable = U32(0x0C);
        var nameOffset = U32(0x10);
        var nameSize = U32(0x14);
        var bssSize = U32(0x1C);
        var codeSections = new HashSet<int> { raw[0x20], raw[0x21], raw[0x22] };
        codeSections.Remove(0);
        var bssSection = raw[0x23];

        var sections = new List<RelSection>((int)sectionCount);
        for (var i = 0u; i < sectionCount; i++)
        {
            var offset = U32(sectionTable + 8 * i);
            var size = U32(sectionTable + 8 * i + 4);
            var fileOffset = offset & ~1u;
            if (fileOffset != 0 && fileOffset + size > raw.Length)
            {
                throw new InvalidDataException($"RSO section {i} extends beyond the file");
            }
            var executable = (offset & 1) != 0 || codeSections.Contains((int)i);
            sections.Add(new RelSection((int)i, fileOffset, size, executable));
        }

        if (bssSection != 0 && (bssSection >= sections.Count || sections[bssSection].FileOffset != 0))
        {
            throw new InvalidDataException($"RSO bss section index {bssSection} is not a section without file bytes");
        }

        var exportTable = U32(0x40);
        var exportLength = U32(0x44);
        var exportNames = U32(0x48);
        var exports = new List<RsoSymbol>((int)(exportLength / 16));
        for (var k = 0u; k < exportLength; k += 16)
        {
            exports.Add(new RsoSymbol(
                ReadString(raw, exportNames + U32(exportTable + k)),
                (int)U32(exportTable + k + 8),
                U32(exportTable + k + 4)));
        }

        var importTable = U32(0x4C);
        var importLength = U32(0x50);
        var importNames = U32(0x54);
        var imports = new List<string>((int)(importLength / 12));
        for (var k = 0u; k < importLength; k += 12)
        {
            imports.Add(ReadString(raw, importNames + U32(importTable + k)));
        }

        var name = nameOffset == 0
            ? string.Empty
            : Encoding.ASCII.GetString(raw, (int)nameOffset, (int)nameSize);
        return new RsoFile(
            raw,
            name,
            bssSize,
            sections,
            ReadRelocations(raw, U32(0x30), U32(0x34)),
            ReadRelocations(raw, U32(0x38), U32(0x3C)),
            exports,
            imports,
            (raw[0x20], U32(0x24)));
    }

    /// <summary>The module's short name: the build's file name without path or extension.</summary>
    public string ShortName
    {
        get
        {
            var name = Name.Replace('\\', '/');
            name = name[(name.LastIndexOf('/') + 1)..];
            var dot = name.LastIndexOf('.');
            return dot > 0 ? name[..dot] : name;
        }
    }

    /// <summary>
    /// The module linked where the game puts it: the file bytes at <paramref name="baseAddress"/>,
    /// its bss at <paramref name="bssAddress"/> (a separate allocation), and its imports at the
    /// addresses <paramref name="resolveImport"/> gives. This is what the SDK's RSOLinkList writes
    /// in guest memory, so the translated code matches the code the game runs.
    /// </summary>
    public RsoImage Link(uint baseAddress, uint bssAddress, Func<string, uint?> resolveImport)
    {
        var data = (byte[])Raw.Clone();
        uint SectionAddress(int index)
        {
            if (index >= Sections.Count)
            {
                throw new InvalidDataException($"RSO relocation names section {index}, beyond the {Sections.Count} sections");
            }
            var section = Sections[index];
            return section.FileOffset != 0 ? baseAddress + section.FileOffset : bssAddress;
        }

        foreach (var relocation in InternalRelocations)
        {
            Apply(data, baseAddress, relocation, SectionAddress((int)relocation.Symbol));
        }

        foreach (var relocation in ExternalRelocations)
        {
            if (relocation.Symbol >= Imports.Count)
            {
                throw new InvalidDataException($"RSO external relocation names import {relocation.Symbol}, beyond the {Imports.Count} imports");
            }
            var import = Imports[(int)relocation.Symbol];
            var address = resolveImport(import) ??
                          throw new InvalidDataException($"RSO import {import} is not exported by the static module");
            Apply(data, baseAddress, relocation, address);
        }

        return new RsoImage(this, data, baseAddress, bssAddress);
    }

    private static void Apply(byte[] data, uint baseAddress, RsoRelocation relocation, uint symbolAddress)
    {
        var value = unchecked(symbolAddress + relocation.Addend);
        var offset = (int)relocation.Offset;
        var site = baseAddress + relocation.Offset;
        switch (relocation.Type)
        {
            case RelocationType.R_PPC_NONE:
            case RelocationType.R_RVL_NONE:
                break;
            case RelocationType.R_PPC_ADDR32:
                WriteUInt32(data, offset, value);
                break;
            case RelocationType.R_PPC_ADDR16_LO:
                WriteUInt16(data, offset, (ushort)value);
                break;
            case RelocationType.R_PPC_ADDR16_HI:
                WriteUInt16(data, offset, (ushort)(value >> 16));
                break;
            case RelocationType.R_PPC_ADDR16_HA:
                WriteUInt16(data, offset, (ushort)((value + 0x8000) >> 16));
                break;
            case RelocationType.R_PPC_REL24:
            {
                var delta = unchecked(value - site);
                if ((int)delta < -0x02000000 || (int)delta >= 0x02000000)
                {
                    throw new InvalidDataException($"RSO branch at 0x{site:X8} cannot reach 0x{value:X8}");
                }
                var word = ReadUInt32(data, (uint)offset);
                WriteUInt32(data, offset, (word & 0xFC000003) | (delta & 0x03FFFFFC));
                break;
            }
            case RelocationType.R_PPC_REL14:
            {
                var delta = unchecked(value - site);
                if ((int)delta < -0x8000 || (int)delta >= 0x8000)
                {
                    throw new InvalidDataException($"RSO conditional branch at 0x{site:X8} cannot reach 0x{value:X8}");
                }
                var word = ReadUInt32(data, (uint)offset);
                WriteUInt32(data, offset, (word & 0xFFFF0003) | (delta & 0xFFFC));
                break;
            }
            default:
                throw new NotSupportedException($"RSO relocation type {relocation.Type} at 0x{site:X8} is not handled");
        }
    }

    private static List<RsoRelocation> ReadRelocations(byte[] raw, uint offset, uint length)
    {
        if (offset + length > raw.Length)
        {
            throw new InvalidDataException("RSO relocation table extends beyond the file");
        }
        var relocations = new List<RsoRelocation>((int)(length / 12));
        for (var k = 0u; k < length; k += 12)
        {
            var info = ReadUInt32(raw, offset + k + 4);
            relocations.Add(new RsoRelocation(
                ReadUInt32(raw, offset + k),
                (RelocationType)(info & 0xFF),
                info >> 8,
                ReadUInt32(raw, offset + k + 8)));
        }
        return relocations;
    }

    private static string ReadString(byte[] raw, uint offset)
    {
        var end = Array.IndexOf(raw, (byte)0, (int)offset);
        if (end < 0)
        {
            throw new InvalidDataException($"RSO string at 0x{offset:X} is not terminated");
        }
        return Encoding.ASCII.GetString(raw, (int)offset, end - (int)offset);
    }

    internal static uint ReadUInt32(byte[] data, uint offset)
    {
        if (offset + 4 > data.Length)
        {
            throw new InvalidDataException($"RSO read at 0x{offset:X} is beyond the file");
        }
        return BinaryPrimitives.ReadUInt32BigEndian(data.AsSpan((int)offset, 4));
    }

    private static void WriteUInt32(byte[] data, int offset, uint value) =>
        BinaryPrimitives.WriteUInt32BigEndian(data.AsSpan(offset, 4), value);

    private static void WriteUInt16(byte[] data, int offset, ushort value) =>
        BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(offset, 2), value);
}

/// <summary>An RSO relocation: <see cref="Offset"/> from the module's start.</summary>
public sealed record RsoRelocation(uint Offset, RelocationType Type, uint Symbol, uint Addend);

/// <summary>An exported name: <see cref="Offset"/> within <see cref="Section"/> (0xFFF1 = absolute value).</summary>
public sealed record RsoSymbol(string Name, int Section, uint Offset);
