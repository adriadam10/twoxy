using System.Collections.Generic;
using System.Linq;
using Translator.Core.Loading;
using Translator.Core.Parsing.Rel;

namespace Translator.Core.Parsing.Rso;

/// <summary>
/// The prelinked RSO modules' code, for the lifter and the code generator: the game loads a module where its file
/// loader left it, which can differ from the address the translator linked it at (SMG2's HomeButtonMenuWrapperRSO
/// moves by 0x40 in French and 0x80 in Spanish), so the translated code takes the difference at run time.
/// Every lis/addis that a relocation of the module into itself fills (ADDR16_HA) adds
/// <c>RsoLoadDelta(module)</c>, which the runtime sets when the game links the module (hle/os/os_rso.cpp); the
/// ADDR16_LO half that follows (addi, a load or store displacement) is right as linked, since the high register
/// already holds the real address minus it. A switch over a jump table in the module subtracts it from the
/// selector, whose words the game relocated. Set once by the CLI before translating; empty without modules.
/// </summary>
public static class RsoRelocatable
{
    /// <summary>The <see cref="Ir.IrValue"/> kind of the delta; its constant is the module's index.</summary>
    public const string DeltaKind = "rso_delta";

    private static Dictionary<uint, int> s_highWords = new();
    private static List<(AddressRange Range, int Module)> s_code = new();

    public static void Configure(IReadOnlyList<RsoImage> modules)
    {
        var high = new Dictionary<uint, int>();
        var code = new List<(AddressRange, int)>();
        for (var i = 0; i < modules.Count; i++)
        {
            foreach (var relocation in modules[i].InternalCodeRelocations())
            {
                if (relocation.Type == RelocationType.R_PPC_ADDR16_HA)
                {
                    high[relocation.Word] = i;
                }
            }
            code.AddRange(modules[i].ExecutableRanges.Select(r => (r, i)));
        }
        s_highWords = high;
        s_code = code;
    }

    /// <summary>The module whose relocation fills the high half at this lis/addis, if one does.</summary>
    public static int? HighWordModule(uint address) => s_highWords.TryGetValue(address, out var m) ? m : null;

    /// <summary>The module whose code holds this address, if one does.</summary>
    public static int? CodeModule(uint address)
    {
        foreach (var (range, module) in s_code)
        {
            if (range.Contains(address))
            {
                return module;
            }
        }
        return null;
    }
}
