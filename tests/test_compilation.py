"""Integration tests: python3 tests/test_compilation.py /path/to/lab4."""

import operator
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


BINARY = str(Path(sys.argv.pop(1)).resolve())
ROOT = Path(__file__).resolve().parents[1]


def run_source(source, mode="compile"):
    with tempfile.TemporaryDirectory(prefix="myinterpreter-test-") as folder:
        path = Path(folder) / "input.txt"
        path.write_text(source)
        return subprocess.run([BINARY, str(path), "--mode", mode],
                              capture_output=True, text=True, timeout=5)


def read_triads(output):
    triads = []
    for index, operation, first, second in re.findall(
            r"^(\d+)\) (\S+)  ([^,]+), ([^\n]+)$", output, re.MULTILINE):
        assert int(index) == len(triads)
        triads.append((operation, first, second))
    assert triads, output
    for operation, first, second in triads:
        for operand in (first, second):
            if operand.startswith("("):
                assert 0 <= int(operand[1:-1]) < len(triads), (operation, operand)
    return triads


def execute_scalar_code(triads):
    """Small independent test oracle for scalar IR, including branch execution.

    Only the tests use this executor; the product still prints intermediate code.
    """
    variables, results = {}, {}
    flag, returned = False, None

    def value(operand):
        if operand.startswith("("):
            return results[int(operand[1:-1])]
        if operand in ("true", "false"):
            return operand == "true"
        if operand in variables:
            return variables[operand]
        return float(operand) if "." in operand or "e" in operand.lower() else int(operand)

    operations = {"+": operator.add, "-": operator.sub, "*": operator.mul,
                  "<": operator.lt, "<=": operator.le, ">": operator.gt,
                  ">=": operator.ge, "==": operator.eq, "!=": operator.ne}
    pc = 0
    for _ in range(20000):
        operation, first, second = triads[pc]
        if operation in ("decl", "proc", "prolog", "epilog", "nop"):
            pass
        elif operation == "endp":
            break
        elif operation == "ret":
            return returned, variables
        elif operation == "test":
            flag = bool(value(first))
        elif operation == "if":
            pc = int((first if flag else second)[1:-1])
            continue
        elif operation == "go":
            pc = int(first[1:-1])
            continue
        elif operation == "return":
            returned = value(first)
        elif "->" in operation:
            cast = {"i": int, "b": bool, "d": float}[operation[-1]]
            results[pc] = cast(value(first))
        else:
            match = re.fullmatch(r"(int32|real64|bool)(.+)", operation)
            assert match, operation
            data_type, symbol = match.groups()
            if symbol == "=":
                variables[first] = value(second)
            elif symbol in ("u+", "u-", "!", "load"):
                unary = {"u+": operator.pos, "u-": operator.neg,
                         "!": operator.not_, "load": lambda x: x}
                results[pc] = unary[symbol](value(first))
            elif symbol == "/":
                result = value(first) / value(second)
                results[pc] = int(result) if data_type == "int32" else result
            elif symbol == "%":
                left, right = value(first), value(second)
                results[pc] = left - int(left / right) * right
            else:
                results[pc] = operations[symbol](value(first), value(second))
        pc += 1
        if pc == len(triads):
            break
    raise AssertionError("IR did not return from main")


class CompilationTests(unittest.TestCase):
    def compile(self, source):
        process = run_source(source)
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        return read_triads(process.stdout), process.stdout

    def evaluate(self, body):
        triads, _ = self.compile("int main() {" + body + "}")
        return execute_scalar_code(triads)

    def test_reduction_and_precedence(self):
        triads, output = self.compile("int main() { return ((2 + 3) * (8 - 1)); }")
        self.assertEqual(execute_scalar_code(triads)[0], 35)
        tree = output.split("Сокращённое дерево операций:\n")[1].split("\nПромежуточный код")[0]
        for wrapper in ("expression", "addition", "multiplication", "parentheses", "(", ")"):
            self.assertNotIn(wrapper, tree)
        self.assertRegex(tree, r"\* : int\n\s+\+ : int\n\s+2 : int\n\s+3 : int")

    def test_all_requested_conversions(self):
        triads, _ = self.compile("""int main() {
            int x = 2; bool b = x; double d = x;
            int y = b; double z = b; return y;
        }""")
        operations = [row[0] for row in triads]
        for conversion in ("i->b", "i->d", "b->i", "b->d"):
            self.assertIn(conversion, operations)
        self.assertEqual(execute_scalar_code(triads)[0], 1)

    def test_mixed_operations_and_unary(self):
        result, variables = self.evaluate("""
            bool b = true; double d = b + 2.5;
            int x = -b + +b; bool c = !x;
            return (d > 3) + c;
        """)
        self.assertEqual(result, 2)
        self.assertEqual(variables["main.d"], 3.5)

    def test_nested_if_and_loop_execution(self):
        result, _ = self.evaluate("""
            int x = 0; int i = 0;
            for (i = 0; i < 5; i = i + 1) {
                if (i < 3) { if (i == 1) x = x + 10; else x = x + 1; }
                else x = x + 100;
            }
            return x;
        """)
        self.assertEqual(result, 212)

    def test_return_goes_to_common_epilog(self):
        triads, _ = self.compile("""int main() {
            int i = 0; for (i = 0; i < 10; i = i + 1) {
                if (i == 2) return i + 40;
            } return 999;
        }""")
        self.assertEqual(execute_scalar_code(triads)[0], 42)
        epilog = next(i for i, row in enumerate(triads) if row[0] == "epilog")
        jumps = [triads[i + 1] for i, row in enumerate(triads[:-1]) if row[0] == "return"]
        self.assertTrue(jumps)
        for row in jumps:
            if row[0] == "epilog":  # неявный return 0 в конце main
                continue
            self.assertEqual(row, ("go", f"({epilog})", "_"))

    def test_short_circuit_skips_division(self):
        result, variables = self.evaluate("""
            bool a = false && (1 / 0); bool b = true || (1 / 0);
            bool c = true && (false || 3); return a + b + c;
        """)
        self.assertEqual(result, 2)
        self.assertFalse(variables["main.a"])
        self.assertTrue(variables["main.b"])

    def test_empty_for_and_implicit_main_return(self):
        self.assertEqual(self.evaluate("for (;;) return 42;")[0], 42)
        self.assertEqual(self.evaluate("int x = 1;")[0], 0)

    def test_shadowing_has_unique_names(self):
        result, variables = self.evaluate("int x = 2; { int x = 9; x = x + 1; } return x;")
        self.assertEqual(result, 2)
        self.assertEqual(variables["main.x$1"], 10)

    def test_all_methods_receivers_and_recursion(self):
        triads, _ = self.compile("""
            class C { int f() { return g(); } int g() { return f(); } };
            int afterClass = 7;
            int main() { C a; C b; int x = a.f(); b.g(); return afterClass; }
        """)
        procedures = [row[1] for row in triads if row[0] == "proc"]
        self.assertEqual(procedures, ["C.f", "C.g", "main"])
        self.assertIn(("call", "C.g", "this"), triads)
        self.assertIn(("call", "C.f", "main.a"), triads)
        self.assertIn(("call", "C.g", "main.b"), triads)
        self.assertIn(("decl", "afterClass", "int"), triads)

    def test_left_operand_is_read_before_call(self):
        triads, _ = self.compile("""
            int x = 1; class C { int f() { x = 9; return 2; } };
            int main() { C a; return x + a.f(); }
        """)
        load = next(i for i, row in enumerate(triads) if row == ("int32load", "x", "_"))
        call = next(i for i, row in enumerate(triads) if row == ("call", "C.f", "main.a"))
        self.assertLess(load, call)
        self.assertIn(("int32+", f"({load})", f"({call})"), triads)

    def test_unused_methods_and_false_branches_are_checked(self):
        for source in (
            "class C { int unused() { return missing; } }; int main() {}",
            "int main() { if (false) missing = 1; return 0; }",
            "class C {}; int main() { C a; return a + 1; }",
            "int main() { return 1.5 % 2; }",
        ):
            with self.subTest(source=source):
                process = run_source(source)
                self.assertEqual(process.returncode, 2, process.stdout + process.stderr)
                self.assertNotIn("Промежуточный код (триады):", process.stdout)

    def test_example_compiles(self):
        self.compile((ROOT / "examples/triads.txt").read_text())

    def test_interpretation_modes_still_work(self):
        process = run_source("int main() { int x = 1; return x + 2; }", "auto")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertIn("main() : int = 3", process.stdout)
        for mode in ("on", "off"):
            process = run_source("int main() { int x = 1; }", mode)
            self.assertEqual(process.returncode, 0, process.stdout + process.stderr)

    def test_on_and_auto_do_not_execute_method_definitions(self):
        source = (ROOT / "tests/interpretation_regression.txt").read_text()
        for mode in ("on", "auto"):
            with self.subTest(mode=mode):
                process = run_source(source, mode)
                self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
                for expected in ("main() : int = 308", "calls : int = 0",
                                 "unusedCalls : int = 0", "counter : int = 0",
                                 "shortAnd : bool = false", "shortOr : bool = true",
                                 "first : int = 1", "second : int = 1"):
                    self.assertIn(expected, process.stdout)

    def test_on_and_auto_execute_finite_recursion(self):
        source = (ROOT / "tests/interpretation_regression.txt").read_text()
        source = source.replace("// a.rec();", "a.rec();")
        for mode in ("on", "auto"):
            with self.subTest(mode=mode):
                process = run_source(source, mode)
                self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
                self.assertIn("counter : int = 10", process.stdout)
                self.assertIn("main() : int = 308", process.stdout)

    def test_on_and_auto_execute_calls_loops_and_return(self):
        source = (ROOT / "tests/interpretation_regression.txt").read_text()
        source = source.replace("int result = 7;", "int result = a.run();")
        for mode in ("on", "auto"):
            with self.subTest(mode=mode):
                process = run_source(source, mode)
                self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
                for expected in ("main() : int = 306", "calls : int = 1",
                                 "unusedCalls : int = 0", "counter : int = 0",
                                 "first : int = 5", "second : int = 1"):
                    self.assertIn(expected, process.stdout)


if __name__ == "__main__":
    unittest.main()
