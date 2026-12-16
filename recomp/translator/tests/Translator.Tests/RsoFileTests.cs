using System.Buffers.Binary;
using System.Text;
using Translator.Core.Disassembly;
using Translator.Core.Ir;
using Translator.Core.Lifting;
using Translator.Core.Parsing.Rso;

namespace Translator.Tests;

// A hand-built RSO module (no game files): one code section, one data section, a separate bss,
// internal relocations against both, and one import.
public sealed class RsoFileTests
{
    private const uint Base = 0x80D00000u;
    private const uint Bss = 0x80E00000u;
    private const uint Foo = 0x80006EA0u;

    private static byte[] BuildModule()
    {
        var d = new byte[0x108];
        void W32(int o, uint v) => BinaryPrimitives.WriteUInt32BigEndian(d.AsSpan(o, 4), v);
        void Str(int o, string s) => Encoding.ASCII.GetBytes(s).CopyTo(d, o);

        W32(0x08, 4); W32(0x0C, 0x58);                 // sections
        W32(0x10, 0xFC); W32(0x14, 11);                // name (at the end)
        W32(0x18, 1); W32(0x1C, 0x20);                 // version, bss size
        d[0x20] = 1; d[0x21] = 1; d[0x22] = 0; d[0x23] = 3;
        W32(0x24, 0); W32(0x28, 0xC); W32(0x2C, 0);
        W32(0x30, 0x98); W32(0x34, 48);                // internal relocations
        W32(0x38, 0xC8); W32(0x3C, 12);                // external relocations
        W32(0x40, 0xD4); W32(0x44, 16); W32(0x48, 0xE4);
        W32(0x4C, 0xEC); W32(0x50, 12); W32(0x54, 0xF8);
        W32(0x60, 0x80); W32(0x64, 0x10);              // section 1: code
        W32(0x68, 0x90); W32(0x6C, 8);                 // section 2: data
        W32(0x70, 0); W32(0x74, 0x20);                // section 3: bss
        Str(0xFC, "dir\\mod.plf");
        W32(0x80, 0x3C600000); W32(0x84, 0x38630000);  // lis r3,bss+4@ha; addi r3,r3,bss+4@l
        W32(0x88, 0x48000001); W32(0x8C, 0x4E800020);  // bl Foo; blr
        W32(0x98, 0x82); W32(0x9C, 3u << 8 | 6); W32(0xA0, 4);
        W32(0xA4, 0x86); W32(0xA8, 3u << 8 | 4); W32(0xAC, 4);
        W32(0xB0, 0x90); W32(0xB4, 1u << 8 | 1); W32(0xB8, 0);   // a function pointer
        W32(0xBC, 0x94); W32(0xC0, 1u << 8 | 1); W32(0xC4, 8);   // a jump-table case (mid-function)
        W32(0xC8, 0x88); W32(0xCC, 0u << 8 | 10); W32(0xD0, 0);  // bl Foo
        W32(0xD4, 0); W32(0xD8, 0); W32(0xDC, 1); W32(0xE0, 0);   // export _prolog: section 1 + 0
        Str(0xE4, "_prolog");
        W32(0xEC, 0); W32(0xF0, 0); W32(0xF4, 0xC8);              // import Foo
        Str(0xF8, "Foo");
        return d;
    }

    private static uint Word(RsoImage image, uint address) =>
        BinaryPrimitives.ReadUInt32BigEndian(image.Data.AsSpan((int)(address - image.BaseAddress), 4));

    [Fact]
    public void LinksAtTheLoadAddressWithASeparateBss()
    {
        var module = RsoFile.Parse(BuildModule());
        var image = module.Link(Base, Bss, name => name == "Foo" ? Foo : null);

        Assert.Equal("mod", module.ShortName);
        Assert.Equal(0x3C6080E0u, Word(image, Base + 0x80));   // (bss + 4) @ha
        Assert.Equal(0x38630004u, Word(image, Base + 0x84));   // (bss + 4) @l
        Assert.Equal(0x4B306E19u, Word(image, Base + 0x88));   // bl back to the DOL, link bit kept
        Assert.Equal(Base + 0x80, Word(image, Base + 0x90));
    }

    [Fact]
    public void FunctionStartsKeepExportsAndPointersButNotJumpTableCases()
    {
        var image = RsoFile.Parse(BuildModule()).Link(Base, Bss, _ => Foo);

        var starts = image.FunctionStarts();

        Assert.Equal(new[] { Base + 0x80 }, starts.Keys);
        Assert.Equal("_prolog", starts[Base + 0x80]);
        Assert.Equal(new[] { (Base + 0x80, Base + 0x90) },
            image.ExecutableRanges.Select(static r => (r.Start, r.End)));
    }

    [Fact]
    public void CodeRelocationsIntoTheModuleKeepTheirLinkedValues()
    {
        var image = RsoFile.Parse(BuildModule()).Link(Base, Bss, _ => Foo);

        var relocations = image.InternalCodeRelocations();

        Assert.Equal(new[]
        {
            new RsoCodeRelocation(Base + 0x80, Translator.Core.Parsing.Rel.RelocationType.R_PPC_ADDR16_HA, Bss + 4),
            new RsoCodeRelocation(Base + 0x84, Translator.Core.Parsing.Rel.RelocationType.R_PPC_ADDR16_LO, Bss + 4),
        }, relocations);
    }

    // What RsoRelocatable relies on: loaded `delta` away, the linked high half plus the delta and the linked low half
    // still make the real address, whatever carry the game's own @ha takes (here 0x7FFC crosses 0x8000).
    [Theory]
    [InlineData(0x40u)]
    [InlineData(0x80u)]
    [InlineData(0x7FFCu)]
    public void TheLinkedLowHalfWithTheHighHalfPlusTheDeltaIsTheRealAddress(uint delta)
    {
        var linked = RsoFile.Parse(BuildModule()).Link(Base, Bss, _ => Foo);
        var moved = RsoFile.Parse(BuildModule()).Link(Base + delta, Bss + delta, _ => Foo);

        var high = (Word(linked, Base + 0x80) & 0xFFFF) << 16;
        var low = (uint)(short)(Word(linked, Base + 0x84) & 0xFFFF);
        Assert.Equal(Bss + delta + 4, unchecked(high + delta + low));
        var realHigh = (Word(moved, Base + delta + 0x80) & 0xFFFF) << 16;
        var realLow = (uint)(short)(Word(moved, Base + delta + 0x84) & 0xFFFF);
        Assert.Equal(Bss + delta + 4, unchecked(realHigh + realLow));
    }

    [Fact]
    public void TheLifterAddsTheLoadDeltaOnlyToTheModulesHighHalves()
    {
        var image = RsoFile.Parse(BuildModule()).Link(Base, Bss, _ => Foo);
        var lis = new PpcOperand[] { new PpcRegisterOperand("r3", 3), new PpcImmediateOperand(unchecked((short)0x80E0)) };
        try
        {
            RsoRelocatable.Configure(new[] { image });
            var lifted = new PpcLifter().Lift(new List<PpcInstruction>
            {
                PpcInstruction.Synthetic(Base + 0x80, 0x3C6080E0, "lis", lis),
                PpcInstruction.Synthetic(Base + 0x8C, 0x3C6080E0, "lis", lis),   // not a relocation's
            });

            var moduleHigh = lifted[0].Ir;
            Assert.Equal(2, moduleHigh.Count);
            var add = Assert.IsType<IrBinary>(moduleHigh[1]);
            Assert.Equal(("r3", "add", RsoRelocatable.DeltaKind, 0L), (add.Destination, add.Op, add.Right.Kind, add.Right.Constant!.Value));
            Assert.Single(lifted[1].Ir);
            Assert.Equal(0, RsoRelocatable.CodeModule(Base + 0x84));
            Assert.Null(RsoRelocatable.CodeModule(Base + 0x90));
        }
        finally
        {
            RsoRelocatable.Configure(Array.Empty<RsoImage>());
        }
    }

    [Fact]
    public void AnImportTheStaticModuleDoesNotExportIsAnError()
    {
        var module = RsoFile.Parse(BuildModule());

        Assert.Throws<InvalidDataException>(() => module.Link(Base, Bss, _ => null));
    }
}
