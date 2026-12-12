using System.Globalization;
using System.Numerics;

namespace Day11;

public enum Operation { Add, SubtractFrom } // acc = acc + X | acc = X - acc

public enum Condition { Always, Less, Greater } // (none) | if acc < Y | if acc > Y

public readonly record struct Instruction(
    Operation Operation, BigInteger Operand, Condition Condition = Condition.Always, BigInteger Threshold = default);

/// <summary>The integers First..Last, both inclusive (First &lt;= Last).</summary>
public readonly record struct Interval(BigInteger First, BigInteger Last)
{
    public BigInteger Count => Last - First + 1;
}

/// <summary>
/// Parsing, forward execution (Part 1) and reverse execution over interval sets (Part 2).
/// Every accumulator value is an exact BigInteger, so no program is rejected for its magnitude.
/// </summary>
public static class Solver
{
    public static readonly BigInteger Part1Initial = 2026;
    public static readonly BigInteger Part2Target = 2026;

    // ---- Parsing ----
    //
    // instruction := "acc = " ("acc + " number | number " - acc") [" if acc " ("<" | ">") " " number]
    // number      := ["-"] digits in canonical form (no "+", no redundant leading zero, no "-0"), any size
    // Lines are separated by LF; one CR before the LF (or at the end of the input) is dropped.
    // Empty lines are rejected.

    public static IReadOnlyList<Instruction> ParseProgram(string input)
    {
        var program = new List<Instruction>();
        ReadOnlySpan<char> rest = input;
        for (int lineNumber = 1; !rest.IsEmpty; lineNumber++)
        {
            int end = rest.IndexOf('\n');
            ReadOnlySpan<char> line = end < 0 ? rest : rest[..end];
            rest = end < 0 ? [] : rest[(end + 1)..];
            if (line.EndsWith('\r'))
            {
                line = line[..^1];
            }
            if (line.IsEmpty)
            {
                throw Malformed(lineNumber, line, "empty line");
            }
            program.Add(ParseInstruction(line, lineNumber));
        }
        if (program.Count == 0)
        {
            throw new FormatException("input contains no instructions");
        }
        return program;
    }

    public static Instruction ParseInstruction(ReadOnlySpan<char> text, int lineNumber = 1)
    {
        ReadOnlySpan<char> rest = text;
        if (!Consume(ref rest, "acc = "))
        {
            throw Malformed(lineNumber, text, "expected \"acc = \"");
        }
        Operation operation;
        BigInteger operand;
        if (Consume(ref rest, "acc + "))
        {
            operation = Operation.Add;
            operand = ParseNumber(NextToken(ref rest), lineNumber, text);
        }
        else
        {
            operation = Operation.SubtractFrom;
            operand = ParseNumber(NextToken(ref rest), lineNumber, text);
            if (!Consume(ref rest, " - acc"))
            {
                throw Malformed(lineNumber, text, "expected \"acc + X\" or \"X - acc\"");
            }
        }
        if (rest.IsEmpty)
        {
            return new Instruction(operation, operand);
        }
        if (!Consume(ref rest, " if acc "))
        {
            throw Malformed(lineNumber, text, "expected the end of the line or \" if acc < Y\" / \" if acc > Y\"");
        }
        Condition condition = Consume(ref rest, "< ") ? Condition.Less
            : Consume(ref rest, "> ") ? Condition.Greater
            : throw Malformed(lineNumber, text, "expected \"<\" or \">\" followed by a space");
        BigInteger threshold = ParseNumber(NextToken(ref rest), lineNumber, text);
        if (!rest.IsEmpty)
        {
            throw Malformed(lineNumber, text, "unexpected text after the condition");
        }
        return new Instruction(operation, operand, condition, threshold);
    }

    /// <summary>A canonical decimal integer of any size; the syntax is checked before BigInteger.Parse.</summary>
    public static BigInteger ParseNumber(ReadOnlySpan<char> token, int lineNumber = 1, ReadOnlySpan<char> text = default)
    {
        ReadOnlySpan<char> digits = token.StartsWith('-') ? token[1..] : token;
        if (digits.IsEmpty)
        {
            throw Malformed(lineNumber, text, "missing number");
        }
        if (digits.ContainsAnyExceptInRange('0', '9'))
        {
            throw Malformed(lineNumber, text, "invalid number");
        }
        if ((digits.Length > 1 && digits[0] == '0') || (digits.Length < token.Length && digits is "0"))
        {
            throw Malformed(lineNumber, text, "non-canonical number");
        }
        return BigInteger.Parse(token, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture);
    }

    private static bool Consume(ref ReadOnlySpan<char> rest, string prefix)
    {
        if (!rest.StartsWith(prefix, StringComparison.Ordinal))
        {
            return false;
        }
        rest = rest[prefix.Length..];
        return true;
    }

    private static ReadOnlySpan<char> NextToken(ref ReadOnlySpan<char> rest)
    {
        int space = rest.IndexOf(' ');
        ReadOnlySpan<char> token = space < 0 ? rest : rest[..space];
        rest = rest[token.Length..];
        return token;
    }

    private static FormatException Malformed(int lineNumber, ReadOnlySpan<char> text, string reason) =>
        new($"line {lineNumber}: {reason} in \"{text}\"");

    // ---- Part 1: forward execution ----

    /// <summary>Strict comparison on the incoming accumulator.</summary>
    public static bool ConditionHolds(Instruction instruction, BigInteger acc) => instruction.Condition switch
    {
        Condition.Always => true,
        Condition.Less => acc < instruction.Threshold,
        Condition.Greater => acc > instruction.Threshold,
        _ => throw new ArgumentOutOfRangeException(nameof(instruction)),
    };

    /// <summary>One instruction; a false condition returns the accumulator without any arithmetic.</summary>
    public static BigInteger Step(Instruction instruction, BigInteger acc) =>
        !ConditionHolds(instruction, acc) ? acc : instruction.Operation switch
        {
            Operation.Add => acc + instruction.Operand,
            Operation.SubtractFrom => instruction.Operand - acc,
            _ => throw new ArgumentOutOfRangeException(nameof(instruction)),
        };

    public static BigInteger Run(IReadOnlyList<Instruction> program, BigInteger initial)
    {
        BigInteger acc = initial;
        foreach (Instruction instruction in program)
        {
            acc = Step(instruction, acc);
        }
        return acc;
    }

    public static BigInteger Part1(IReadOnlyList<Instruction> program) => Run(program, Part1Initial);

    // ---- Part 2: reverse execution over normalized interval lists ----
    //
    // A normalized list is sorted, and its intervals are disjoint and non-adjacent, so every integer of
    // the set lies in exactly one interval. The preimage of a set S under one instruction is the union of
    //   executed: { p : condition(p) and op(p) in S } = op^-1(S) clipped to the condition's true domain
    //   skipped:  { p : not condition(p) and p in S } = S clipped to the false domain
    // (only the first for unconditional instructions). op is a bijection of the integers: p = v - X for
    // "acc + X" (keeps the order of intervals), p = X - v for "X - acc" (reverses it).

    /// <summary>The preimage of a normalized list under one instruction, normalized.</summary>
    public static List<Interval> ReverseStep(Instruction instruction, IReadOnlyList<Interval> outputs)
    {
        var executed = new List<Interval>(outputs.Count);
        bool reflect = instruction.Operation == Operation.SubtractFrom;
        for (int k = 0; k < outputs.Count; k++)
        {
            Interval output = outputs[reflect ? outputs.Count - 1 - k : k];
            Interval inverse = reflect
                ? new Interval(instruction.Operand - output.Last, instruction.Operand - output.First)
                : new Interval(output.First - instruction.Operand, output.Last - instruction.Operand);
            if (Clip(inverse, instruction, holds: true) is { } predecessors)
            {
                executed.Add(predecessors);
            }
        }
        if (instruction.Condition == Condition.Always)
        {
            return executed;
        }
        var skipped = new List<Interval>(outputs.Count);
        foreach (Interval output in outputs)
        {
            if (Clip(output, instruction, holds: false) is { } unchanged)
            {
                skipped.Add(unchanged);
            }
        }
        return Merge(executed, skipped);
    }

    /// <summary>
    /// The part of the interval where the condition evaluates to <paramref name="holds"/>, or null:
    /// acc &lt; Y is true for p &lt;= Y - 1 and false for p &gt;= Y; acc &gt; Y is true for p &gt;= Y + 1
    /// and false for p &lt;= Y.
    /// </summary>
    public static Interval? Clip(Interval interval, Instruction instruction, bool holds)
    {
        if (instruction.Condition == Condition.Always)
        {
            return holds ? interval : null;
        }
        BigInteger y = instruction.Threshold;
        (BigInteger first, BigInteger last) = (instruction.Condition, holds) switch
        {
            (Condition.Less, true) => (interval.First, BigInteger.Min(interval.Last, y - 1)),
            (Condition.Less, false) => (BigInteger.Max(interval.First, y), interval.Last),
            (Condition.Greater, true) => (BigInteger.Max(interval.First, y + 1), interval.Last),
            (Condition.Greater, false) => (interval.First, BigInteger.Min(interval.Last, y)),
            _ => throw new ArgumentOutOfRangeException(nameof(instruction)),
        };
        return first <= last ? new Interval(first, last) : null;
    }

    /// <summary>Linear merge of two normalized lists, coalescing overlapping and adjacent intervals.</summary>
    public static List<Interval> Merge(IReadOnlyList<Interval> a, IReadOnlyList<Interval> b)
    {
        var result = new List<Interval>(a.Count + b.Count);
        int i = 0, j = 0;
        while (i < a.Count || j < b.Count)
        {
            Interval next = j == b.Count || (i < a.Count && a[i].First <= b[j].First) ? a[i++] : b[j++];
            if (result.Count > 0 && next.First <= result[^1].Last + 1)
            {
                result[^1] = result[^1] with { Last = BigInteger.Max(result[^1].Last, next.Last) };
            }
            else
            {
                result.Add(next);
            }
        }
        return result;
    }

    /// <summary>The complete normalized set of initial accumulators for which the program ends at the target.</summary>
    public static IReadOnlyList<Interval> Preimage(IReadOnlyList<Instruction> program, BigInteger target)
    {
        IReadOnlyList<Interval> current = [new Interval(target, target)];
        for (int i = program.Count - 1; i >= 0 && current.Count > 0; i--)
        {
            current = ReverseStep(program[i], current);
        }
        return current;
    }

    public static bool IsNormalized(IReadOnlyList<Interval> intervals)
    {
        for (int i = 0; i < intervals.Count; i++)
        {
            if (intervals[i].First > intervals[i].Last || (i > 0 && intervals[i - 1].Last + 1 >= intervals[i].First))
            {
                return false;
            }
        }
        return true;
    }

    /// <summary>The number of integers in a normalized list; disjointness means none is counted twice.</summary>
    public static BigInteger CountValues(IReadOnlyList<Interval> intervals)
    {
        if (!IsNormalized(intervals))
        {
            throw new ArgumentException("the interval list is not normalized", nameof(intervals));
        }
        BigInteger total = BigInteger.Zero;
        foreach (Interval interval in intervals)
        {
            total += interval.Count;
        }
        return total;
    }

    public static BigInteger Part2(IReadOnlyList<Instruction> program) => CountValues(Preimage(program, Part2Target));
}
