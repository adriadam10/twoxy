using System.Collections.Generic;
using System.Linq;
using Translator.Core.Loading;
using Translator.Core.Parsing.Rel;

namespace Translator.Core.Parsing.Rso;

/// <summary>
/// An RSO module linked at the address the game loads it to (<see cref="RsoFile.Link"/>): its bytes
/// as RSOLinkList leaves them, and what the translator needs from it (code ranges, function starts).
/// </summary>
public sealed class RsoImage
{
    private const int AbsoluteSection = 0xFFF1;

    public RsoImage(RsoFile module, byte[] data, uint baseAddress, uint bssAddress)
    {
        Module = module;
        Data = data;
        BaseAddress = baseAddress;
        BssAddress = bssAddress;
        Range = AddressRange.FromStartAndSize(baseAddress, (uint)data.Length);
    }

    public RsoFile Module { get; }
    public byte[] Data { get; }
    public uint BaseAddress { get; }
    public uint BssAddress { get; }
    public AddressRange Range { get; }

    public IEnumerable<AddressRange> ExecutableRanges => Module.Sections
        .Where(static s => s.Executable && s.FileOffset != 0 && s.Size > 0)
        .Select(s => AddressRange.FromStartAndSize(BaseAddress + s.FileOffset, s.Size));

    public uint? SectionAddress(int index)
    {
        if (index == AbsoluteSection)
        {
            return 0;
        }
        if (index < 0 || index >= Module.Sections.Count)
        {
            return null;
        }
        var section = Module.Sections[index];
        return section.FileOffset != 0 ? BaseAddress + section.FileOffset : BssAddress;
    }

    /// <summary>
    /// Every function start the module's own tables give, with its exported name where it has one:
    /// the exports in code sections (_prolog, _epilog and _unresolved among them), the prolog the
    /// header names, and each internal
    /// relocation that forms a code address (vtables and callbacks as ADDR32 words, addresses built
    /// with lis/addi as ADDR16_HA/LO pairs). Branch relocations (REL24/REL14) are not starts: the
    /// call-graph walk follows them. A relocated code address that is not exported must follow the
    /// end of another function (zero padding, blr, or an unconditional b): a switch's jump table
    /// is a run of ADDR32 words too, and its cases (after the bctr, or mid-function) are not starts
    /// (HomeButtonMenuWrapperRSO: 50 such words, none exported).
    /// </summary>
    public IReadOnlyDictionary<uint, string?> FunctionStarts()
    {
        var starts = new SortedDictionary<uint, string?>();
        bool IsCode(uint address) => (address & 3) == 0 && ExecutableRanges.Any(r => r.Contains(address));

        foreach (var export in Module.Exports)
        {
            if (SectionAddress(export.Section) is { } section && export.Section != AbsoluteSection &&
                IsCode(section + export.Offset))
            {
                starts.TryAdd(section + export.Offset, export.Name);
            }
        }

        if (SectionAddress(Module.Prolog.Section) is { } prologSection && IsCode(prologSection + Module.Prolog.Offset))
        {
            starts.TryAdd(prologSection + Module.Prolog.Offset, null);
        }

        bool FollowsFunctionEnd(uint address)
        {
            var offset = address - BaseAddress;
            if (offset < 4)
            {
                return false;
            }
            var previous = RsoFile.ReadUInt32(Data, offset - 4);
            return previous == 0 || previous == 0x4E800020 || (previous & 0xFC000003) == 0x48000000;
        }

        foreach (var relocation in Module.InternalRelocations)
        {
            if (relocation.Type is not (RelocationType.R_PPC_ADDR32 or RelocationType.R_PPC_ADDR16_LO))
            {
                continue;
            }
            if (SectionAddress((int)relocation.Symbol) is { } section &&
                Module.Sections[(int)relocation.Symbol].Executable)
            {
                var target = section + relocation.Addend;
                if (IsCode(target) && (starts.ContainsKey(target) || FollowsFunctionEnd(target)))
                {
                    starts.TryAdd(target, null);
                }
            }
        }

        return starts;
    }
}
