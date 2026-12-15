using Translator.Core.Analysis;
using Xunit;

namespace Translator.Tests;

public sealed class StateFreeComponentDemotionTests
{
    // Callee -> callers: 0 is called by 1 and 2, 1 by 3; 4 is unrelated, 5 calls 4.
    private static readonly Dictionary<int, List<int>> Callers = new()
    {
        [0] = [1, 2],
        [1] = [3],
        [2] = [],
        [3] = [],
        [4] = [5],
        [5] = [],
    };

    [Fact]
    public void DemotingACalleeTakesEveryTransitiveCaller()
    {
        var demoted = new HashSet<int>();
        var added = StateFreeComponentDemotion.Demote(0, Callers, demoted);
        Assert.Equal(new[] { 0, 1, 2, 3 }, demoted.Order());
        Assert.Equal(0, added[0]);
        Assert.DoesNotContain(4, demoted);
        Assert.DoesNotContain(5, demoted);
    }

    [Fact]
    public void AlreadyDemotedComponentsAreNotAddedTwice()
    {
        var demoted = new HashSet<int> { 1, 3 };
        var added = StateFreeComponentDemotion.Demote(0, Callers, demoted);
        Assert.Equal(new[] { 0, 2 }, added.Order());
        Assert.Equal(new[] { 0, 1, 2, 3 }, demoted.Order());
    }

    [Fact]
    public void ACallerOnlyComponentDemotesItselfAlone()
    {
        var demoted = new HashSet<int>();
        StateFreeComponentDemotion.Demote(3, Callers, demoted);
        Assert.Equal(new[] { 3 }, demoted);
    }
}
