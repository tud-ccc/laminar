"""CLI regressions. RFLOW_PARSER must point to a freshly built frontend."""
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

PARSER = os.environ["RFLOW_PARSER"]
ROOT = Path(__file__).resolve().parents[3]


class Diagnostics(unittest.TestCase):
    def compile(self, source):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "example.ulf"
            path.write_text(source)
            return subprocess.run([PARSER, str(path)], capture_output=True, text=True, timeout=20)

    def error(self, source, expected):
        result = self.compile(source)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertNotIn("panicked", result.stderr)
        self.assertNotIn("stack backtrace", result.stderr)
        self.assertIn(expected, result.stderr)
        self.assertIn("example.ulf", result.stderr)
        return result.stderr

    def test_missing_instance_and_port(self):
        text = self.error(
            "reactor Worker { input x:int output y:int }\n"
            "reactor Main { instance worker:Worker=Worker()\n"
            "work.y -> worker.x\nworker.missing -> worker.x }",
            "reactor instance `work` not found")
        self.assertIn("worker", text)
        self.assertIn("output port `missing` not found", text)
        self.assertIn("2 error(s)", text)

    def test_unknown_reactor_in_deployment(self):
        self.error("reactor R {} deployment { instance x:Missing=Missing() }", "reactor `Missing` not found")

    def test_connection_delay_diagnostic(self):
        prefix = ("reactor A { output y:int }\nreactor B { input x:int }\n"
                  "deployment {\n instance a:A=A()\n instance b:B=B()\n")
        for delay, expected in [("-1", "non-negative"),
                                ("9223372036854775807 sec", "non-negative"),
                                ("missing", "unsupported time expression")]:
            with self.subTest(delay=delay):
                line = f" a.y -> b.x after {delay}"
                message = self.error(prefix + line + "\n}", expected)
                self.assertIn("1 error(s)", message)
                self.assertIn(f"example.ulf:6:{line.index(delay) + 1}", message)

        # Endpoint lookup failures must not suppress the independent delay error.
        message = self.error(prefix + " missing.y -> b.x after -1\n}", "non-negative")
        self.assertIn("reactor instance `missing` not found", message)
        self.assertIn("2 error(s)", message)

        for delay, emitted in [("0", "after = 0"), ("10 msec", "after = 10000000")]:
            with self.subTest(valid_delay=delay):
                result = self.compile(prefix + f" a.y -> b.x after {delay}\n}}")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(emitted, result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_connection_widths(self):
        def program(source_width, destination_width):
            return (f"reactor A {{ output {source_width} y:int }} "
                    f"reactor B {{ input {destination_width} x:int }} "
                    "deployment { instance a:A=A() instance b:B=B() a.y -> b.x }")

        for source, destination in [("[3]", "[2]"), ("[2]", "[3]"), ("[2]", ""), ("", "[2]")]:
            with self.subTest(source=source, destination=destination):
                message = self.error(program(source, destination), "connection width mismatch")
                self.assertIn("a.y", message)
                self.assertIn("b.x", message)
                self.assertIn("1 error(s)", message)

        self.error(
            "reactor A { output y:int } reactor B { input x:int } "
            "deployment { instance [3] a:A=A() instance [2] b:B=B() a.y -> b.x }",
            "connection width mismatch")
        self.error(
            "reactor A { output [2] y:int } reactor B { input [2] x:int } "
            "deployment { instance [2] a:A=A() instance b:B=B() a.y -> b.x }",
            "multiport on a reactor bank")
        self.error(
            "reactor A { output [2] y:int } reactor B { input [2] x:int } "
            "deployment { instance a:A=A() instance [2] b:B=B() a.y -> b.x }",
            "multiport on a reactor bank")

        for width in ["", "[1]", "[2]"]:
            with self.subTest(valid_width=width):
                result = self.compile(program(width, width))
                self.assertEqual(result.returncode, 0, result.stderr)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_connection_type_matrix(self):
        types = {"bool": "i1", "int": "i32", "i64": "i64", "double": "f64"}
        for source_type, source_ir in types.items():
            for destination_type, destination_ir in types.items():
                with self.subTest(source=source_type, destination=destination_type):
                    source = (
                        f"reactor A {{ output y:{source_type} }}\n"
                        f"reactor B {{ input x:{destination_type} }}\n"
                        "deployment {\n"
                        "    instance a:A=A()\n"
                        "    instance b:B=B()\n"
                        "    a.y -> b.x\n"
                        "}\n"
                    )
                    if source_type != destination_type:
                        message = self.error(source, "connection type mismatch")
                        self.assertIn(f"`a.y` has payload type `{source_ir}`", message)
                        # Miette may wrap the diagnostic across multiple lines.
                        self.assertIn("`b.x`", message)
                        self.assertIn(f"payload type `{destination_ir}`", message)
                        self.assertIn("example.ulf:6:14", message)
                        self.assertIn("1 error(s)", message)
                    else:
                        result = self.compile(source)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertIn('"rflow.connect"', result.stdout)
                        if os.environ.get("RFLOW_OPT"):
                            checked = subprocess.run(
                                [os.environ["RFLOW_OPT"]], input=result.stdout,
                                capture_output=True, text=True, timeout=20)
                            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_parameters(self):
        self.error("reactor R(n:int) {} deployment { instance x:R=R() }", "missing required parameter `n`")
        self.error("reactor R(n:int=1) {} deployment { instance x:R=R(nn=2) }", "parameter `nn` not found")
        self.error("reactor R(n:int=1) {} deployment { instance x:R=R(n=1,n=2) }", "duplicate parameter")
        self.error("reactor R(n) {}", "requires an explicit type")
        self.error("reactor R { state n:int=missing }", "value `missing` not found")

    def test_initializer_reference_types(self):
        cases = [
            ("reactor R(p:bool=true) { state n:int=p; } deployment { instance r:R=R() }", "p", "i1", "i32"),
            ("reactor A(p:int=0) {} reactor R { state x:bool=true; instance a:A=A(p=x) }", "x", "i1", "i32"),
            ("reactor R { state x:int=1; state n:i64=x; }", "x", "i32", "i64"),
            ("reactor R { input x:int state n:int=x; }", "x", "!rflow.input<i32>", "i32"),
            ("reactor R { logical action a:int state n:int=a; }", "a", "!rflow.action", "i32"),
        ]
        for source, name, actual, expected in cases:
            with self.subTest(name=name, actual=actual):
                message = self.error(source, f"initializer reference `{name}` has type `{actual}`")
                self.assertIn(f"expected `{expected}`", message)
                self.assertIn("1 error(s)", message)

        valid = [
            "reactor R(p:int=1) { state n:i32=p; state m:int32_t=n; } deployment { instance r:R=R() }",
            "reactor A(p:i32=0) {} reactor R(q:int=1) { state x:int32_t=q; instance a:A=A(p=x) } deployment { instance r:R=R() }",
            "reactor R(p:bool=true) { state n:i1=p; } deployment { instance r:R=R() }",
        ]
        for source in valid:
            with self.subTest(valid=source):
                result = self.compile(source)
                self.assertEqual(result.returncode, 0, result.stderr)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_parameter_defaults_at_declaration(self):
        for declaration, expected in [
            ("reactor R(p:int=missing) {}", "value `missing` not found"),
            ("reactor R(p:int=1.5) {}", "declared type `int`"),
            ("reactor R(p:u32=-1) {}", "declared type `u32`"),
            ("reactor R(p:int={=foo()=}) {}", "unsupported C expression"),
            ("reactor R(p:int=1,q:int=p) {}", "dependent default evaluation is not supported"),
            ("reactor R(p:int=q,q:int=1) {}", "dependent default evaluation is not supported"),
            ("reactor R(p:int=p) {}", "dependent default evaluation is not supported"),
        ]:
            for instances in ["", " deployment { instance a:R=R() instance b:R=R() }"]:
                with self.subTest(declaration=declaration, instances=bool(instances)):
                    message = self.error(declaration + instances, expected)
                    self.assertIn("1 error(s)", message)

        # An override must not hide an invalid declaration or resolve it in the caller.
        self.error("reactor R(p:int=missing) {} deployment { instance r:R=R(p=1) }",
                   "value `missing` not found")
        self.error("reactor R(p:int=missing) {} reactor Host(missing:int=1) { instance r:R=R() }",
                   "value `missing` not found")

        for source in [
            "reactor R(p:int=42,q:bool=true,n:u32=4294967295) {}",
            "reactor R(p:int=42) {} deployment { instance a:R=R() instance b:R=R(p=32) }",
            "reactor R(p:int) {}",
        ]:
            with self.subTest(valid=source):
                result = self.compile(source)
                self.assertEqual(result.returncode, 0, result.stderr)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_unsupported(self):
        self.error("reactor R { timer t(0,period) }", "unsupported time expression")
        self.error("reactor R { state n:int={=foo()=} }", "unsupported C expression")
        self.error("reactor R { state n:Unknown=0 }", "unsupported type")
        self.error("reactor R { reaction(reset) {= =} }", "reaction reference `reset`")
        self.error("reactor R { reaction(startup) => child.out {= =} }", "nested reaction port")

    def test_time_and_numeric_errors(self):
        self.error("reactor R { timer t(0,10 bogus) }", "time unit")
        self.error("reactor R { timer t(0,-1) }", "non-negative")
        self.error("reactor R { timer t(0,18446744073709551615 sec) }", "i64")
        self.error("reactor R { state x:int=999999999999999999999999999 }", "out of range")
        self.error("reactor R { state x:int=1.5 }", "declared type")

    def test_syntax(self):
        self.error("target uC { platform: Native } main reactor {}", "syntax error")
        self.error("reactor R { timer t(10 msec) }", "syntax error")
        self.error("reactor R { a.x -> }", "syntax error")

    def test_integer_ranges(self):
        for type_name, values in [
            ("u32", [0, 3000000000, 4294967295]),
            ("uint32_t", [0, 4294967295]),
            ("i32", [-2147483648, 2147483647]),
            ("int32_t", [-2147483648, 2147483647]),
            ("u64", [0, 9223372036854775807]),
            ("uint64_t", [0, 9223372036854775807]),
            ("size_t", [0, 9223372036854775807]),
        ]:
            for value in values:
                with self.subTest(type=type_name, value=value):
                    result = self.compile(f"reactor R {{ state n:{type_name}={value}; }}")
                    self.assertEqual(result.returncode, 0, result.stderr)
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                 capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

        for type_name, values in [
            ("u32", [-1, 4294967296]),
            ("uint32_t", [-1, 4294967296]),
            ("i32", [-2147483649, 2147483648]),
            ("u64", [-1]), ("uint64_t", [-1]), ("size_t", [-1]),
        ]:
            for value in values:
                with self.subTest(invalid_type=type_name, value=value):
                    self.error(f"reactor R {{ state n:{type_name}={value}; }}", "declared type")

        # The AST currently stores integer literals in i64, even for u64 declarations.
        self.error("reactor R { state n:u64=18446744073709551615; }", "out of range")
        result = self.compile("reactor R(n:u32=0) {} deployment { instance r:R=R(n={=4294967295=}) }")
        self.assertEqual(result.returncode, 0, result.stderr)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)
        self.error("reactor R(n:u32=0) {} deployment { instance r:R=R(n={=-1=}) }", "declared type")

    def test_reaction_and_duplicates(self):
        self.error("reactor R { reaction(missing) {= =} }", "reaction reference")
        self.error("reactor R {} reactor R {}", "duplicate reactor")
        self.error("reactor R { state x:int=0; state x:int=1; }", "duplicate declaration")

    def test_reaction_name_does_not_shadow_value(self):
        for body in [
            "state x:int=0; reaction x(startup) {= =} state y:int=x;",
            "reaction x(startup) {= =} state x:int=0; state y:int=x;",
        ]:
            with self.subTest(body=body):
                result = self.compile(f"reactor R {{ {body} }}")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertNotIn("panicked", result.stderr)
                # Inspect the SSA operand, not just whether parsing succeeded.
                states = re.findall(r'(%[\w]+) = "rflow.state"\((%[\w]+)\)', result.stdout)
                self.assertEqual(len(states), 2, result.stdout)
                self.assertEqual(states[1][1], states[0][0], result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

        self.error("reactor R { reaction x(startup) {= =} state y:int=x; }",
                   "value `x` not found")

    def test_valid_boolean_and_parameter_prefix(self):
        result = self.compile("reactor R(trueValue:int=4) { state x:int=trueValue state ok:bool=True reaction(startup) {= =} } deployment { instance r:R=R() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("arith.constant true", result.stdout)

    def test_unsupported_lf_fixtures(self):
        for filename, message in [
            ("ContainedPorts.ulf", "nested reaction port"),
            ("ArrayState.ulf", "syntax error"),
            ("Shutdown.ulf", "syntax error"),
        ]:
            with self.subTest(filename=filename):
                self.error((Path(__file__).parent / "fixtures" / filename).read_text(), message)

    def test_annotation_width_and_suggestion(self):
        self.error("reactor R { @max_pending_events(0) logical action a:int }", "positive integer")
        self.error("reactor R { input [0] x:int }", "unsupported width")
        text = self.error("reactor R { state count:int=0; reaction(startup) => counx {= =} }", "counx")
        self.assertIn("did you mean `count`", text)
        self.error("reactor R { input x:int output x:int }", "duplicate declaration")

    def test_existing_examples(self):
        for path in sorted((ROOT / "test/ulf").glob("*.ulf")):
            with self.subTest(path=path.name):
                result = subprocess.run([PARSER, str(path)], capture_output=True, text=True, timeout=20)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("rflow.reactor", result.stdout)
                opt = os.environ.get("RFLOW_OPT")
                if opt:
                    checked = subprocess.run([opt], input=result.stdout, capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)


if __name__ == "__main__":
    unittest.main()
