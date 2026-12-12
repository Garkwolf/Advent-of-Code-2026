// Dependency-free test runner for Day11.Solver. Exit code 0 when every check passes, 1 otherwise.
using System.Diagnostics;
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Text.RegularExpressions;
using Day11;

return Tests.RunAll();

static partial class Tests
{
    private static int checks;
    private static int failures;
    private static (int Steps, long IntervalSum) lastCheckedRun; // reverse steps compared by the last CheckedPreimage

    private static readonly string? RepositoryRoot = FindRepositoryRoot();
    private static readonly BigInteger Int64Min = long.MinValue;
    private static readonly BigInteger Int64Max = long.MaxValue;

    private const string Example = """
        acc = acc + 48 if acc < 460
        acc = 1538 - acc
        acc = 2109 - acc if acc > 1055
        acc = acc + 513
        acc = acc + -8 if acc > 1554
        acc = 3937 - acc
        acc = 4773 - acc if acc > 2385
        acc = acc + 1 if acc > 2380
        acc = 4765 - acc if acc < 2382
        acc = acc + -1 if acc < 2384
        acc = 4769 - acc if acc < 2385
        acc = acc + -359
        """;

    private static readonly Interval[] ExampleSolutions =
    [
        new(412, 412), new(415, 416), new(421, 424), new(429, 430), new(433, 433), new(438, 438), new(441, 442),
        new(447, 450), new(455, 456), new(459, 460), new(463, 464), new(469, 472), new(477, 478), new(481, 481),
        new(486, 486), new(489, 490), new(495, 498), new(503, 504), new(507, 507),
    ];

    public static int RunAll()
    {
        (string Name, Action Body)[] tests =
        [
            ("example", TestExample),
            ("command line", TestCommandLine),
            ("operations and conditions", TestOperationsAndConditions),
            ("predecessor counts", TestPredecessorCounts),
            ("clipping and reflection", TestClippingAndReflection),
            ("merging", TestMerging),
            ("parsing", TestParsing),
            ("BigInteger regressions", TestBigIntegerRegressions),
            ("huge solution counts", TestHugeCounts),
            ("generated small programs", TestGeneratedSmall),
            ("generated large programs", TestGeneratedLarge),
            ("actual input", TestActualInput),
        ];
        Console.WriteLine($"Day 11 C# tests on .NET {Environment.Version}");
        foreach ((string name, Action body) in tests)
        {
            int before = failures;
            var timer = Stopwatch.StartNew();
            try
            {
                body();
            }
            catch (Exception error)
            {
                failures++;
                Console.Error.WriteLine($"FAILED: {name}: unexpected {error.GetType().Name}: {error.Message}");
            }
            Console.WriteLine($"{(failures == before ? "ok  " : "FAIL")} {name} ({timer.ElapsedMilliseconds} ms)");
        }
        Console.WriteLine(failures == 0 ? $"All {checks} checks passed" : $"{failures} of {checks} checks failed");
        return failures == 0 ? 0 : 1;
    }

    // ---- Minimal assertions ----

    private static void Check(bool condition, [CallerArgumentExpression(nameof(condition))] string? expression = null,
                              [CallerLineNumber] int line = 0)
    {
        checks++;
        if (!condition)
        {
            failures++;
            Console.Error.WriteLine($"FAILED (line {line}): {expression}");
        }
    }

    private static void Throws<TException>(Action action, [CallerArgumentExpression(nameof(action))] string? expression = null,
                                           [CallerLineNumber] int line = 0) where TException : Exception
    {
        bool thrown = false;
        try
        {
            action();
        }
        catch (TException)
        {
            thrown = true;
        }
        catch (Exception)
        {
        }
        Check(thrown, $"{expression} throws {typeof(TException).Name}", line);
    }

    private static bool SameIntervals(IReadOnlyList<Interval> a, IReadOnlyList<Interval> b) => a.SequenceEqual(b);

    // ---- Independent references (no Solver code) ----

    private readonly record struct ReferenceInstruction(bool Reflect, BigInteger X, char Comparison, BigInteger Y)
    {
        public bool Holds(BigInteger acc) => Comparison switch { '<' => acc < Y, '>' => acc > Y, _ => true };
    }

    [GeneratedRegex(@"^acc = (?:acc \+ (?<add>-?[0-9]+)|(?<sub>-?[0-9]+) - acc)(?: if acc (?<cmp>[<>]) (?<y>-?[0-9]+))?$")]
    private static partial Regex ReferenceSyntax();

    private static ReferenceInstruction[] ReferenceParse(string text) => text.ReplaceLineEndings("\n").Trim('\n').Split('\n')
        .Select(line => ReferenceSyntax().Match(line))
        .Select(m => new ReferenceInstruction(
            m.Groups["sub"].Success,
            BigInteger.Parse(m.Groups["sub"].Success ? m.Groups["sub"].Value : m.Groups["add"].Value),
            m.Groups["cmp"].Success ? m.Groups["cmp"].Value[0] : ' ',
            m.Groups["y"].Success ? BigInteger.Parse(m.Groups["y"].Value) : BigInteger.Zero))
        .ToArray();

    private static BigInteger ReferenceRun(ReferenceInstruction[] program, BigInteger acc)
    {
        foreach (ReferenceInstruction i in program)
        {
            if (i.Holds(acc))
            {
                acc = i.Reflect ? i.X - acc : acc + i.X;
            }
        }
        return acc;
    }

    // Every preimage lies in [-B, B], B = |T| + sum |X_i|: each executed step maps p to +-p + X_i.
    private static SortedSet<BigInteger> BruteForce(ReferenceInstruction[] program, BigInteger target)
    {
        BigInteger bound = BigInteger.Abs(target) + program.Aggregate(BigInteger.Zero, (sum, i) => sum + BigInteger.Abs(i.X));
        var result = new SortedSet<BigInteger>();
        for (BigInteger x = -bound; x <= bound; x++)
        {
            if (ReferenceRun(program, x) == target)
            {
                result.Add(x);
            }
        }
        return result;
    }

    // Backwards over explicit sets of single values.
    private static SortedSet<BigInteger> ReverseExplicit(ReferenceInstruction[] program, BigInteger target)
    {
        var current = new SortedSet<BigInteger> { target };
        for (int k = program.Length - 1; k >= 0; k--)
        {
            ReferenceInstruction i = program[k];
            var previous = new SortedSet<BigInteger>();
            foreach (BigInteger v in current)
            {
                BigInteger p = i.Reflect ? i.X - v : v - i.X;
                if (i.Holds(p))
                {
                    previous.Add(p);
                }
                if (!i.Holds(v))
                {
                    previous.Add(v);
                }
            }
            current = previous;
        }
        return current;
    }

    // Backwards over half-open intervals [Start, End), combined by sorting and a union sweep.
    private readonly record struct HalfOpen(BigInteger Start, BigInteger End);

    private static List<HalfOpen> HalfOpenStep(ReferenceInstruction i, List<HalfOpen> outputs)
    {
        var pieces = new List<HalfOpen>();
        foreach (HalfOpen o in outputs)
        {
            HalfOpen inverse = i.Reflect ? new HalfOpen(i.X - o.End + 1, i.X - o.Start + 1) : new HalfOpen(o.Start - i.X, o.End - i.X);
            pieces.Add(i.Comparison switch
            {
                '<' => inverse with { End = BigInteger.Min(inverse.End, i.Y) },
                '>' => inverse with { Start = BigInteger.Max(inverse.Start, i.Y + 1) },
                _ => inverse,
            });
            if (i.Comparison == '<')
            {
                pieces.Add(o with { Start = BigInteger.Max(o.Start, i.Y) });
            }
            else if (i.Comparison == '>')
            {
                pieces.Add(o with { End = BigInteger.Min(o.End, i.Y + 1) });
            }
        }
        var union = new List<HalfOpen>();
        foreach (HalfOpen piece in pieces.Where(p => p.Start < p.End).OrderBy(p => p.Start))
        {
            if (union.Count > 0 && piece.Start <= union[^1].End)
            {
                union[^1] = union[^1] with { End = BigInteger.Max(union[^1].End, piece.End) };
            }
            else
            {
                union.Add(piece);
            }
        }
        return union;
    }

    private static List<Interval> AsInclusive(List<HalfOpen> intervals) => intervals.Select(h => new Interval(h.Start, h.End - 1)).ToList();

    // Runs production and reference backwards in lockstep, checking the invariants after every step.
    private static IReadOnlyList<Interval> CheckedPreimage(string text, BigInteger target)
    {
        IReadOnlyList<Instruction> program = Solver.ParseProgram(text);
        ReferenceInstruction[] reference = ReferenceParse(text);
        IReadOnlyList<Interval> current = [new Interval(target, target)];
        var expected = new List<HalfOpen> { new(target, target + 1) };
        Check(program.Count == reference.Length);
        int steps = 0;
        long intervalSum = 0;
        for (int k = program.Count - 1; k >= 0; k--)
        {
            current = Solver.ReverseStep(program[k], current);
            expected = HalfOpenStep(reference[k], expected);
            Check(Solver.IsNormalized(current));
            Check(SameIntervals(current, AsInclusive(expected)));
            steps++;
            intervalSum += current.Count;
        }
        Check(steps == program.Count);
        Check(SameIntervals(current, Solver.Preimage(program, target)));
        lastCheckedRun = (steps, intervalSum);
        return current;
    }

    // Endpoints and interior points must reach the target, the neighbouring gap values must not.
    // (This only samples the set; completeness comes from the reference comparisons.)
    private static void Replay(string text, IReadOnlyList<Interval> intervals, BigInteger target)
    {
        IReadOnlyList<Instruction> program = Solver.ParseProgram(text);
        ReferenceInstruction[] reference = ReferenceParse(text);
        foreach (Interval interval in intervals)
        {
            foreach (BigInteger x in new[] { interval.First, interval.Last, (interval.First + interval.Last) / 2 })
            {
                Check(Solver.Run(program, x) == target && ReferenceRun(reference, x) == target);
            }
            foreach (BigInteger gap in new[] { interval.First - 1, interval.Last + 1 })
            {
                Check(Solver.Run(program, gap) != target && ReferenceRun(reference, gap) != target);
            }
        }
    }

    private static SortedSet<BigInteger> Expand(IReadOnlyList<Interval> intervals)
    {
        var values = new SortedSet<BigInteger>();
        foreach (Interval interval in intervals)
        {
            for (BigInteger x = interval.First; x <= interval.Last; x++)
            {
                values.Add(x);
            }
        }
        return values;
    }

    private static string? FindRepositoryRoot()
    {
        for (DirectoryInfo? directory = new(AppContext.BaseDirectory); directory is not null; directory = directory.Parent)
        {
            if (File.Exists(Path.Combine(directory.FullName, "tests", "day11_example.txt")))
            {
                return directory.FullName;
            }
        }
        return null;
    }

    // ---- Tests ----

    private static void TestExample()
    {
        IReadOnlyList<Instruction> program = Solver.ParseProgram(Example);
        Check(program.Count == 12);
        Check(program[0] == new Instruction(Operation.Add, 48, Condition.Less, 460));
        Check(program[1] == new Instruction(Operation.SubtractFrom, 1538));
        Check(Solver.Part1(program) == 3545);
        Check(Solver.Part2(program) == 40);
        Check(SameIntervals(Solver.Preimage(program, 2026), ExampleSolutions));

        // The 40 values themselves, from three independent references.
        ReferenceInstruction[] reference = ReferenceParse(Example);
        SortedSet<BigInteger> values = Expand(ExampleSolutions);
        Check(values.Count == 40);
        Check(values.SetEquals(BruteForce(reference, 2026)));
        Check(values.SetEquals(ReverseExplicit(reference, 2026)));
        Check(SameIntervals(CheckedPreimage(Example, 2026), ExampleSolutions));
        Replay(Example, ExampleSolutions, 2026);
        for (BigInteger x = -500; x <= 5000; x += 7)
        {
            Check(Solver.Run(program, x) == ReferenceRun(reference, x));
        }

        Check(RepositoryRoot is not null);
        string fixture = File.ReadAllText(Path.Combine(RepositoryRoot!, "tests", "day11_example.txt"));
        Check(Solver.ParseProgram(fixture).SequenceEqual(program));
    }

    private static void TestCommandLine()
    {
        string solver = Path.Combine(AppContext.BaseDirectory, "Day11.dll");
        (int code, string output, string errors) Run(params string[] arguments)
        {
            var start = new ProcessStartInfo("dotnet") { RedirectStandardOutput = true, RedirectStandardError = true };
            start.ArgumentList.Add(solver);
            foreach (string argument in arguments)
            {
                start.ArgumentList.Add(argument);
            }
            using Process process = Process.Start(start)!;
            string output = process.StandardOutput.ReadToEnd();
            string errors = process.StandardError.ReadToEnd();
            process.WaitForExit();
            return (process.ExitCode, output, errors);
        }
        string newline = Environment.NewLine;
        Check(Run(Path.Combine(RepositoryRoot!, "tests", "day11_example.txt")) ==
              (0, $"Day 11 - Part 1: 3545{newline}Day 11 - Part 2: 40{newline}", ""));
        var missing = Run(Path.Combine(RepositoryRoot!, "tests", "does_not_exist.txt"));
        Check(missing.code == 1 && missing.output == "" && missing.errors.StartsWith("Error: "));
        Check(Run().code == 1);
        string malformed = Path.Combine(Path.GetTempPath(), $"day11-malformed-{Environment.ProcessId}.txt");
        File.WriteAllText(malformed, "acc = acc + 1\nacc = acc - 1\n");
        try
        {
            Check(Run(malformed) == (1, "", $"Error: line 2: invalid number in \"acc = acc - 1\"{newline}"));
        }
        finally
        {
            File.Delete(malformed);
        }
    }

    private static void TestOperationsAndConditions()
    {
        // Every operation and condition, with the accumulator below, at and above the threshold.
        foreach (Operation operation in Enum.GetValues<Operation>())
        {
            foreach (Condition condition in Enum.GetValues<Condition>())
            {
                var instruction = new Instruction(operation, -7, condition, -3);
                foreach (BigInteger acc in new BigInteger[] { -4, -3, -2 })
                {
                    bool holds = condition switch { Condition.Less => acc < -3, Condition.Greater => acc > -3, _ => true };
                    BigInteger executed = operation == Operation.Add ? acc - 7 : -7 - acc;
                    Check(Solver.ConditionHolds(instruction, acc) == holds);
                    Check(Solver.Step(instruction, acc) == (holds ? executed : acc));
                }
            }
        }
        // Strict comparisons: equal to the threshold satisfies neither condition.
        Check(Solver.Step(new Instruction(Operation.Add, 1, Condition.Less, 5), 5) == 5);
        Check(Solver.Step(new Instruction(Operation.Add, 1, Condition.Greater, 5), 5) == 5);
        // The condition is tested on the incoming value, not on the result.
        Check(Solver.Step(new Instruction(Operation.Add, 10, Condition.Less, 3), 2) == 12);
        Check(Solver.Step(new Instruction(Operation.SubtractFrom, 0, Condition.Greater, 0), 5) == -5);
        // Identities.
        Check(Solver.Step(new Instruction(Operation.Add, 0), -9) == -9);
        Check(Solver.Step(new Instruction(Operation.SubtractFrom, 8), 4) == 4);
        Check(Solver.Run(Solver.ParseProgram("acc = acc + 3\nacc = 10 - acc\nacc = acc + -1 if acc > 6"), 1) == 6); // 6 > 6 is false
    }

    private static void TestPredecessorCounts()
    {
        var absolute = new Instruction(Operation.SubtractFrom, 0, Condition.Less, 0); // acc = |acc|
        Check(SameIntervals(Solver.ReverseStep(absolute, [new(5, 5)]), [new(-5, -5), new(5, 5)])); // two
        Check(SameIntervals(Solver.ReverseStep(absolute, [new(0, 0)]), [new(0, 0)])); // one
        Check(Solver.ReverseStep(absolute, [new(-5, -5)]).Count == 0); // none
        Check(SameIntervals(Solver.ReverseStep(absolute, [new(-3, 4)]), [new(-4, 4)])); // folded halves merge
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, 0), [new(1, 2), new(7, 7)]), [new(1, 2), new(7, 7)]));
        // A conditional identity: both branches give the same value, merged into one interval.
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, 0, Condition.Less, 3), [new(-5, 9)]), [new(-5, 9)]));
        // Empty input set.
        Check(Solver.ReverseStep(absolute, []).Count == 0);
        Check(Solver.Preimage(Solver.ParseProgram("acc = acc + 1 if acc > 5\nacc = 0 - acc if acc < 0"), -1).Count == 0);
    }

    private static void TestClippingAndReflection()
    {
        var less = new Instruction(Operation.Add, 0, Condition.Less, 10);
        var greater = new Instruction(Operation.Add, 0, Condition.Greater, 10);
        Check(Solver.Clip(new(5, 20), less, true) == new Interval(5, 9));
        Check(Solver.Clip(new(5, 20), less, false) == new Interval(10, 20));
        Check(Solver.Clip(new(5, 20), greater, true) == new Interval(11, 20));
        Check(Solver.Clip(new(5, 20), greater, false) == new Interval(5, 10));
        Check(Solver.Clip(new(10, 10), less, true) is null && Solver.Clip(new(9, 9), less, true) == new Interval(9, 9));
        Check(Solver.Clip(new(10, 10), greater, true) is null && Solver.Clip(new(11, 11), greater, true) == new Interval(11, 11));
        Check(Solver.Clip(new(10, 10), less, false) == new Interval(10, 10) && Solver.Clip(new(10, 10), greater, false) == new Interval(10, 10));
        Check(Solver.Clip(new(1, 2), new Instruction(Operation.Add, 0), false) is null);

        // Reflection reverses the order of intervals and swaps each interval's endpoints.
        var reflect = new Instruction(Operation.SubtractFrom, 10);
        Check(SameIntervals(Solver.ReverseStep(reflect, [new(1, 2), new(5, 6), new(20, 30)]), [new(-20, -10), new(4, 5), new(8, 9)]));
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, -4), [new(1, 2), new(5, 6)]), [new(5, 6), new(9, 10)]));
        // Only the executed branch, or only the skipped branch, survives.
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, -100, Condition.Less, 0), [new(1, 5)]), [new(1, 5)])); // skipped only
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, 100, Condition.Less, 0), [new(-10, -5)]), [new(-110, -105)])); // executed only
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, 100, Condition.Less, 0), [new(1, 5)]), [new(-99, -95), new(1, 5)])); // both
        Check(SameIntervals(Solver.ReverseStep(new Instruction(Operation.Add, 100, Condition.Greater, 0), [new(-5, -1)]), [new(-5, -1)]));
        Check(Solver.ReverseStep(new Instruction(Operation.Add, 100, Condition.Greater, 0), [new(50, 60)]).Count == 0);
    }

    private static void TestMerging()
    {
        Check(SameIntervals(Solver.Merge([new(1, 2)], [new(3, 4)]), [new(1, 4)])); // adjacent
        Check(SameIntervals(Solver.Merge([new(1, 2)], [new(4, 5)]), [new(1, 2), new(4, 5)])); // gap of one integer
        Check(SameIntervals(Solver.Merge([new(1, 5)], [new(3, 8)]), [new(1, 8)])); // overlap
        Check(SameIntervals(Solver.Merge([new(1, 9)], [new(3, 4)]), [new(1, 9)])); // nesting
        Check(SameIntervals(Solver.Merge([new(3, 4)], [new(1, 9)]), [new(1, 9)]));
        Check(SameIntervals(Solver.Merge([new(1, 1), new(5, 5), new(9, 9)], [new(2, 4), new(6, 7)]), [new(1, 7), new(9, 9)])); // chain
        Check(SameIntervals(Solver.Merge([new(1, 2)], [new(1, 2)]), [new(1, 2)])); // duplicates
        Check(SameIntervals(Solver.Merge([], [new(1, 2)]), [new(1, 2)]) && Solver.Merge([], []).Count == 0);
        Check(Solver.IsNormalized([new(1, 2), new(4, 5)]) && !Solver.IsNormalized([new(1, 2), new(3, 5)]));
        Check(!Solver.IsNormalized([new(4, 5), new(1, 2)]) && !Solver.IsNormalized([new(2, 1)]));
        Check(Solver.CountValues([new(-3, 3), new(10, 10)]) == 8 && Solver.CountValues([]) == 0);
        Throws<ArgumentException>(() => Solver.CountValues([new(1, 5), new(3, 8)])); // overlapping: never double-counted
    }

    private static void TestParsing()
    {
        Check(Solver.ParseInstruction("acc = acc + -3 if acc < -4") == new Instruction(Operation.Add, -3, Condition.Less, -4));
        Check(Solver.ParseInstruction("acc = 3 - acc if acc > 0") == new Instruction(Operation.SubtractFrom, 3, Condition.Greater, 0));
        Check(Solver.ParseInstruction("acc = -9223372036854775809 - acc if acc < 18446744073709551616") ==
              new Instruction(Operation.SubtractFrom, Int64Min - 1, Condition.Less, BigInteger.Pow(2, 64)));
        string huge = "-1" + new string('0', 400) + "7";
        Check(Solver.ParseInstruction($"acc = acc + {huge}").Operand == -(BigInteger.Pow(10, 401) + 7));

        Instruction[] expected =
        [
            new(Operation.Add, 1), new(Operation.SubtractFrom, 2, Condition.Greater, -3), new(Operation.Add, -4, Condition.Less, 5),
        ];
        foreach (string text in new[]
        {
            "acc = acc + 1\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5\n",
            "acc = acc + 1\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5",
            "acc = acc + 1\r\nacc = 2 - acc if acc > -3\r\nacc = acc + -4 if acc < 5\r\n",
            "acc = acc + 1\r\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5\r",
        })
        {
            Check(Solver.ParseProgram(text).SequenceEqual(expected));
        }

        foreach (string text in new[] { "", "\n", "\r\n", "\r", "acc = acc + 1\n\nacc = acc + 2", "\nacc = acc + 1",
                                        "acc = acc + 1\n \n", "acc = acc + 1\r\r\n", "acc = acc + 1\n\r" })
        {
            Throws<FormatException>(() => Solver.ParseProgram(text));
        }
        foreach (string text in new[]
        {
            "acc = acc - 5", "acc = acc * 5", "acc = 5 + acc", "acc=acc+5", "acc = acc +5", "acc =  acc + 5", " acc = acc + 5",
            "acc = acc + 5 ", "acc = acc + 5\t", "ACC = acc + 5", "acc = acc + ", "acc = acc", "acc = 5", "acc = 5 - ac",
            "acc = 5 - accc", "acc = 5 -acc", "acc += 5", "acc = acc + 5 if acc <= 3", "acc = acc + 5 if acc == 3",
            "acc = acc + 5 if acc < ", "acc = acc + 5 if acc", "acc = acc + 5 if acc < 3 if acc > 1", "acc = acc + 5 if acc < 3 ",
            "acc = acc + 5 if acc <3", "acc = acc + 5 if 3 > acc", "acc = acc + 5 if acc < acc", "acc = acc + 5 if acc < +3",
            "acc = acc + 5 if acc < 007", "acc = acc + 5 if acc < -0", "acc = acc + +5", "acc = acc + 05", "acc = acc + -0",
            "acc = acc + -", "acc = acc + --5", "acc = acc + 5.0", "acc = acc + 1e3", "acc = acc + 0x10", "acc = acc + 1,000",
            "acc = acc + 1_000", "acc = acc + (5)", "acc = 05 - acc", "acc = -0 - acc", "acc = +5 - acc", "acc = acc + 5\r",
            "acc = acc + \u0661\u0662", "acc = acc + \uff15", "acc = acc + \u22125", "acc = acc + 5\0",
        })
        {
            Throws<FormatException>(() => Solver.ParseInstruction(text));
        }
        try
        {
            Solver.ParseProgram("acc = acc + 1\r\nacc = acc + x\r\n");
            Check(false);
        }
        catch (FormatException error)
        {
            Check(error.Message == "line 2: invalid number in \"acc = acc + x\"");
        }
    }

    private static void TestBigIntegerRegressions()
    {
        // Case A: the executed branch needs a predecessor below INT64_MIN.
        const string caseA = "acc = acc + 1 if acc < -9223372036854775808";
        Check(SameIntervals(CheckedPreimage(caseA, Int64Min), [new(Int64Min - 1, Int64Min)]));
        Check(Solver.CountValues(Solver.Preimage(Solver.ParseProgram(caseA), Int64Min)) == 2);
        Replay(caseA, [new(Int64Min - 1, Int64Min)], Int64Min);

        // Case B: the executed branch needs a predecessor above INT64_MAX.
        const string caseB = "acc = acc + -1 if acc > 9223372036854775807";
        Check(SameIntervals(CheckedPreimage(caseB, Int64Max), [new(Int64Max, Int64Max + 1)]));
        Replay(caseB, [new(Int64Max, Int64Max + 1)], Int64Max);

        // Case C: an intermediate reverse value outside int64 (C++ rejects it); the exact answer is empty.
        const string caseC = "acc = 0 - acc if acc < 0\nacc = acc + 1";
        Check(CheckedPreimage(caseC, Int64Min).Count == 0);
        Check(SameIntervals(Solver.Preimage(Solver.ParseProgram(caseC), 2026), [new(-2025, -2025), new(2025, 2025)]));

        // Forward execution leaving 64 bits and coming back.
        IReadOnlyList<Instruction> roundTrip = Solver.ParseProgram(
            "acc = acc + 9223372036854775807\nacc = 0 - acc\nacc = acc + -9223372036854775807\nacc = -18446744073709551614 - acc");
        Check(Solver.Run(roundTrip, 2026) == 2026 && Solver.Run(roundTrip, Int64Max) == Int64Max);
        Check(SameIntervals(Solver.Preimage(roundTrip, 2026), [new(2026, 2026)]));

        // Operands and thresholds with hundreds of digits.
        BigInteger big = BigInteger.Pow(10, 300) + 12345;
        string bigProgram = $"acc = acc + {big} if acc < {-big}\nacc = {2 * big} - acc if acc > {big}\nacc = acc + -{big}";
        IReadOnlyList<Interval> bigSolutions = CheckedPreimage(bigProgram, -3); // the fold around big gives two values
        Check(SameIntervals(bigSolutions, [new(big - 3, big - 3), new(big + 3, big + 3)]));
        Replay(bigProgram, bigSolutions, -3);

        // Huge positive and negative initial values.
        IReadOnlyList<Instruction> example = Solver.ParseProgram(Example);
        ReferenceInstruction[] reference = ReferenceParse(Example);
        foreach (BigInteger initial in new[] { BigInteger.Pow(2, 1000), -BigInteger.Pow(2, 1000), Int64Min - 1, Int64Max + 1 })
        {
            Check(Solver.Run(example, initial) == ReferenceRun(reference, initial));
        }

        // Reflection and merging far beyond 64 bits.
        BigInteger far = BigInteger.Pow(3, 400);
        var reflect = new Instruction(Operation.SubtractFrom, far);
        Check(SameIntervals(Solver.ReverseStep(reflect, [new(-far - 5, -far), new(far, far + 1)]),
                            [new(-1, 0), new(2 * far, 2 * far + 5)]));
        Check(SameIntervals(Solver.Merge([new(far, far + 10)], [new(far + 11, far + 20)]), [new(far, far + 20)]));
    }

    private static void TestHugeCounts()
    {
        // "if acc > 2^k - 1: acc -= 2^k" for k = n-1 .. 0 removes the binary digits of x in [0, 2^n), so it maps
        // exactly [0, 2^n) to 0: negative values are unchanged, and x >= 2^n loses at most 2^n - 1. A final
        // "acc + 2026" moves the target, so the preimage of 2026 is exactly [0, 2^n - 1] with 2^n values.
        static string Folding(int bits) => string.Join('\n', Enumerable.Range(0, bits).Reverse()
            .Select(k => $"acc = acc + -{BigInteger.Pow(2, k)} if acc > {BigInteger.Pow(2, k) - 1}")
            .Append("acc = acc + 2026"));
        foreach (int bits in new[] { 3, 10, 65, 100, 300 })
        {
            string text = Folding(bits);
            IReadOnlyList<Interval> solutions = Solver.Preimage(Solver.ParseProgram(text), 2026);
            Check(SameIntervals(solutions, [new(0, BigInteger.Pow(2, bits) - 1)]));
            Check(Solver.Part2(Solver.ParseProgram(text)) == BigInteger.Pow(2, bits));
            if (bits <= 100)
            {
                Check(SameIntervals(CheckedPreimage(text, 2026), solutions));
                Replay(text, solutions, 2026);
            }
            if (bits <= 10)
            {
                Check(Expand(solutions).SetEquals(BruteForce(ReferenceParse(text), 2026)));
            }
        }
        Check(Solver.Part2(Solver.ParseProgram(Folding(65))) > ulong.MaxValue);

        // Reflected first: the preimage becomes [-(2^100 - 1), 0].
        string reflected = "acc = 0 - acc\n" + Folding(100);
        Check(SameIntervals(CheckedPreimage(reflected, 2026), [new(1 - BigInteger.Pow(2, 100), 0)]));
    }

    private static string RandomProgram(Random random, int length, Func<BigInteger> operand, Func<BigInteger> threshold)
    {
        var lines = new List<string>();
        for (int i = 0; i < length; i++)
        {
            BigInteger x = operand();
            string line = random.Next(2) == 0 ? $"acc = acc + {x}" : $"acc = {x} - acc";
            int condition = random.Next(3);
            lines.Add(condition == 0 ? line : $"{line} if acc {(condition == 1 ? '<' : '>')} {threshold()}");
        }
        return string.Join(random.Next(2) == 0 ? "\n" : "\r\n", lines);
    }

    private static void TestGeneratedSmall()
    {
        var random = new Random(11);
        int empty = 0, multiple = 0;
        for (int sample = 0; sample < 500; sample++)
        {
            string text = RandomProgram(random, random.Next(1, 8), () => random.Next(-15, 16), () => random.Next(-40, 41));
            BigInteger target = random.Next(-25, 26);
            ReferenceInstruction[] reference = ReferenceParse(text);
            IReadOnlyList<Interval> solutions = CheckedPreimage(text, target);
            SortedSet<BigInteger> values = Expand(solutions);
            Check(values.SetEquals(BruteForce(reference, target)));
            Check(values.SetEquals(ReverseExplicit(reference, target)));
            Check(Solver.CountValues(solutions) == values.Count);
            Replay(text, solutions, target);
            empty += solutions.Count == 0 ? 1 : 0;
            multiple += solutions.Count > 1 ? 1 : 0;
        }
        Check(empty >= 20 && multiple >= 50);
    }

    private static void TestGeneratedLarge()
    {
        var random = new Random(1111);
        BigInteger Big(int maxBits)
        {
            byte[] bytes = new byte[random.Next(1, maxBits / 8 + 1)];
            random.NextBytes(bytes);
            var magnitude = new BigInteger(bytes, isUnsigned: true);
            return random.Next(2) == 0 ? magnitude : -magnitude;
        }
        int nonTrivial = 0;
        for (int sample = 0; sample < 300; sample++)
        {
            // A small program conjugated by a huge shift C (acc' = acc + C) has the preimage of the small one,
            // shifted by C: "acc + X" stays, "X - acc" becomes "(X + 2C) - acc", thresholds and target move by C.
            BigInteger shift = Big(400);
            int length = random.Next(1, 12);
            var smallLines = new List<string>();
            var shiftedLines = new List<string>();
            for (int i = 0; i < length; i++)
            {
                BigInteger x = random.Next(-30, 31), y = random.Next(-80, 81);
                bool reflect = random.Next(2) == 0;
                int condition = random.Next(3);
                string suffix(BigInteger t) => condition == 0 ? "" : $" if acc {(condition == 1 ? '<' : '>')} {t}";
                smallLines.Add((reflect ? $"acc = {x} - acc" : $"acc = acc + {x}") + suffix(y));
                shiftedLines.Add((reflect ? $"acc = {x + 2 * shift} - acc" : $"acc = acc + {x}") + suffix(y + shift));
            }
            BigInteger target = random.Next(-40, 41);
            IReadOnlyList<Interval> small = CheckedPreimage(string.Join('\n', smallLines), target);
            IReadOnlyList<Interval> shifted = CheckedPreimage(string.Join('\n', shiftedLines), target + shift);
            Check(SameIntervals(shifted, small.Select(i => new Interval(i.First + shift, i.Last + shift)).ToList()));
            Replay(string.Join('\n', shiftedLines), shifted, target + shift);
            nonTrivial += small.Count > 1 ? 1 : 0;

            // Random huge operands and thresholds, against the half-open reference.
            string text = RandomProgram(random, random.Next(1, 25), () => Big(256), () => Big(260));
            BigInteger hugeTarget = Big(256);
            Replay(text, CheckedPreimage(text, hugeTarget), hugeTarget);
        }
        Check(nonTrivial >= 50);
    }

    private static void TestActualInput()
    {
        string path = Path.Combine(RepositoryRoot ?? ".", "inputs", "day11.txt");
        if (!File.Exists(path))
        {
            Console.WriteLine("     skipped: personal input inputs/day11.txt not present");
            return;
        }
        string text = File.ReadAllText(path);
        IReadOnlyList<Instruction> program = Solver.ParseProgram(text);
        Check(Solver.Part1(program) == ReferenceRun(ReferenceParse(text), 2026));
        IReadOnlyList<Interval> solutions = CheckedPreimage(text, Solver.Part2Target); // every step against the reference
        (int steps, long intervalSum) = lastCheckedRun;
        Check(steps == program.Count);
        Check(Solver.Part2(program) == Solver.CountValues(solutions));
        Replay(text, solutions, Solver.Part2Target);
        BigInteger negative = solutions.Where(i => i.First < 0).Aggregate(BigInteger.Zero, (sum, i) => sum + BigInteger.Min(i.Last, -1) - i.First + 1);
        BigInteger positive = solutions.Where(i => i.Last > 0).Aggregate(BigInteger.Zero, (sum, i) => sum + i.Last - BigInteger.Max(i.First, 1) + 1);
        Check(negative + positive + (Solver.Run(program, 0) == Solver.Part2Target ? 1 : 0) == Solver.CountValues(solutions));
        Console.WriteLine($"     {program.Count} instructions, {steps} reverse steps compared, interval counts summed over steps {intervalSum}");
        Console.WriteLine($"     {solutions.Count} intervals, {Solver.CountValues(solutions)} values ({negative} negative, " +
                          $"{(Solver.Run(program, 0) == Solver.Part2Target ? 1 : 0)} zero, {positive} positive), " +
                          $"range [{solutions[0].First}, {solutions[^1].Last}], widest {solutions.Max(i => i.Count)}");
    }
}
