namespace Translator.Core.Analysis;

/// <summary>
/// Which state-free components must leave the region when one of them does. A state-free body cannot keep a
/// CpuContext fallback, so every component that reaches a demoted one through direct calls leaves with it.
/// Found on Super Mario Galaxy 2 (0x80050BF0 -> 0x803B60C0): refinement widened a callee's signature past the
/// register budget after admission, and its caller was left with an unavailable call it could not lower.
/// </summary>
public static class StateFreeComponentDemotion
{
    /// <summary>
    /// Adds <paramref name="component"/> and its transitive callers to <paramref name="demoted"/>; returns the
    /// components added by this call, callee first.
    /// </summary>
    public static IReadOnlyList<int> Demote(
        int component,
        IReadOnlyDictionary<int, List<int>> callersByComponent,
        ISet<int> demoted)
    {
        var added = new List<int>();
        var pending = new Stack<int>();
        pending.Push(component);
        while (pending.Count != 0)
        {
            var current = pending.Pop();
            if (!demoted.Add(current)) continue;
            added.Add(current);
            if (callersByComponent.TryGetValue(current, out var callers))
                foreach (var caller in callers)
                    pending.Push(caller);
        }
        return added;
    }
}
