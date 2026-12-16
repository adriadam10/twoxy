using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Translator.Core.IO;
using Translator.Core.Parsing.Dol;

namespace Translator.Core.Parsing.Rso;

/// <summary>
/// The static module's export list (<c>.sel</c>): an RSO header without section contents whose
/// exports name the executable's functions the modules import. Its sections 1 and 2 are the DOL's
/// first two text sections (.init and .text, CodeWarrior's order); section 0xFFF1 is an absolute
/// value. Data exports have no address here: only the SDK's linker knows them at run time
/// (wiikit's <c>rso.py</c>, vs-sr-dev/wiikit, MIT).
/// </summary>
public static class SelFile
{
    private const int AbsoluteSection = 0xFFF1;

    public static IReadOnlyDictionary<string, uint> LoadExports(string path, DolFile dol) =>
        ResolveExports(RsoFile.Parse(TrackedFs.ReadAllBytes(path)), dol);

    public static IReadOnlyDictionary<string, uint> ResolveExports(RsoFile sel, DolFile dol)
    {
        if (sel.Sections.Any(static s => s.FileOffset != 0))
        {
            throw new InvalidDataException("A .sel has no section contents; this file has some");
        }

        var text = dol.ExecutableSections.Where(static s => s.Size > 0).Take(2).ToArray();
        var exports = new Dictionary<string, uint>(StringComparer.Ordinal);
        foreach (var export in sel.Exports)
        {
            uint? address = export.Section switch
            {
                AbsoluteSection => export.Offset,
                1 or 2 when export.Section <= text.Length => text[export.Section - 1].VirtualAddress + export.Offset,
                _ => null,
            };
            if (address is { } value)
            {
                exports.TryAdd(export.Name, value);
            }
        }
        return exports;
    }
}
