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

    /// <summary>
    /// The module's relocations into itself that land in its code, as linked: the instruction word, the relocation
    /// type and the address it resolves to. The game loads the module wherever its file loader left it (SMG2's
    /// HomeButtonMenuWrapperRSO moves with the language's LocalizeData files), so the translated code adds the
    /// difference to every ADDR16_HA result (<see cref="RsoRelocatable"/>) and the runtime checks these words with it.
    /// </summary>
    public IReadOnlyList<RsoCodeRelocation> InternalCodeRelocations()
    {
        var result = new List<RsoCodeRelocation>();
        foreach (var relocation in Module.InternalRelocations)
        {
            var word = BaseAddress + (relocation.Offset & ~3u);
            if (!ExecutableRanges.Any(r => r.Contains(word)) || SectionAddress((int)relocation.Symbol) is not { } section)
            {
                continue;
            }
            if (relocation.Type is RelocationType.R_PPC_REL24 or RelocationType.R_PPC_REL14 or
                RelocationType.R_PPC_NONE or RelocationType.R_RVL_NONE)
            {
                continue;   // a branch within the module moves with it
            }
            if (relocation.Type is not (RelocationType.R_PPC_ADDR16_HA or RelocationType.R_PPC_ADDR16_LO))
            {
                // ADDR16_HI pairs with ori, which a load-address difference would carry into the low half
                throw new NotSupportedException(
                    $"RSO {Module.ShortName}: relocation {relocation.Type} in code at 0x{word:X8} cannot follow the load address");
            }
            if ((relocation.Offset & 3) != 2)
            {
                throw new NotSupportedException(
                    $"RSO {Module.ShortName}: {relocation.Type} at offset 0x{relocation.Offset:X} is not an instruction's immediate");
            }
            result.Add(new RsoCodeRelocation(word, relocation.Type, unchecked(section + relocation.Addend)));
        }
        return result;
    }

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

/// <summary>A relocation in an RSO module's code: its word, its type and the address it resolves to as linked.</summary>
public sealed record RsoCodeRelocation(uint Word, RelocationType Type, uint Value);
