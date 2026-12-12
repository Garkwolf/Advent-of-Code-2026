using System.Globalization;
using System.Text;
using Day11;

if (args.Length != 1)
{
    Console.Error.WriteLine("Usage: Day11 <input-file>");
    return 1;
}

try
{
    // Latin-1 maps every byte to one char, so the parser sees the bytes exactly as the C++ version
    // does (no BOM detection, no decoding errors); anything outside the grammar is rejected there.
    string text = Encoding.Latin1.GetString(File.ReadAllBytes(args[0]));
    IReadOnlyList<Instruction> program = Solver.ParseProgram(text);
    string part1 = Solver.Part1(program).ToString(CultureInfo.InvariantCulture);
    string part2 = Solver.Part2(program).ToString(CultureInfo.InvariantCulture);
    Console.WriteLine($"Day 11 - Part 1: {part1}");
    Console.WriteLine($"Day 11 - Part 2: {part2}");
    return 0;
}
catch (Exception error) when (error is FormatException or IOException or UnauthorizedAccessException)
{
    Console.Error.WriteLine($"Error: {error.Message}");
    return 1;
}
