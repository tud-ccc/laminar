"""CLI regressions. RFLOW_PARSER must point to a freshly built frontend."""
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

PARSER = os.environ["RFLOW_PARSER"]
ROOT = Path(__file__).resolve().parents[3]
EXAMPLES = Path(__file__).resolve().parents[3] / "examples" / "stages"
STAGES = ["read", "parse", "validate", "elaborate", "expanded", "revalidate", "emit"]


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

    def test_invalid_types_do_not_cascade(self):
        for ty, expected in [("none*[2]", "unsupported type"), ("none[2]", "unsupported type"),
                             ("int*[2]", "unsupported type"), ("{=int=}", "unsupported code type")]:
            with self.subTest(type=ty):
                message = self.error(f"reactor R {{ state n:{ty}=true; state m:bool=n; }}", expected)
                self.assertIn("1 error(s)", message)
                self.assertNotIn("cannot use type `none`", message)
                self.assertNotIn("initializer reference", message)
                self.assertNotIn("initializer cannot", message)

    def test_invalid_type_preserves_independent_errors(self):
        message = self.error("reactor R { state n:int*[2]=missing; state n:int=0; }", "unsupported type")
        self.assertIn("value `missing` not found", message)
        self.assertIn("duplicate declaration `n`", message)
        self.assertIn("3 error(s)", message)

    def test_invalid_parameter_types_do_not_cascade(self):
        for source in [
            "reactor R(p:int*[2]=true, q:bool=p) {} deployment { instance r:R=R(p=false) }",
            "reactor Host { instance r:R=R(p=false) } reactor R(p:int*[2]=true) {}",
            "reactor R { state bad:int*[2]; instance s:S=S(p=bad) } reactor S(p:bool=true) {}",
        ]:
            with self.subTest(source=source):
                message = self.error(source, "unsupported type")
                self.assertIn("1 error(s)", message)

    def test_invalid_port_type_preserves_connection_checks(self):
        prefix = ("reactor A { output y:int*[2] } reactor B { input x:bool } "
                  "deployment { instance a:A=A() instance b:B=B() ")
        message = self.error(prefix + "a.y -> b.x }", "unsupported type")
        self.assertIn("1 error(s)", message)
        self.assertNotIn("connection type mismatch", message)
        message = self.error(prefix + "a.y -> b.missing after -1 }", "unsupported type")
        self.assertIn("input port `missing` not found", message)
        self.assertIn("non-negative", message)
        self.assertIn("3 error(s)", message)
        message = self.error(prefix.replace("output y", "output [3] y").replace("input x", "input [2] x")
                             + "a.y -> b.x }", "unsupported type")
        self.assertIn("connection width mismatch", message)
        self.assertIn("2 error(s)", message)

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

    def test_multiport_expansion_limit(self):
        for parent in ["deployment", "reactor Host"]:
            for width in [10001, 9223372036854775807]:
                with self.subTest(parent=parent, width=width):
                    source = (f"reactor A {{ output [{width}] out:int }} "
                              f"reactor B {{ input [{width}] inp:int }} "
                              f"{parent} {{ instance x:A=A() instance y:B=B()\n"
                              "x.out -> y.inp }")
                    message = self.error(source,
                        "multiport connection expansion exceeds the limit of 10000 channel connections")
                    self.assertIn("1 error(s)", message)
                    self.assertIn("example.ulf:2:1", message)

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
            "connection width mismatch")
        self.error(
            "reactor A { output [2] y:int } reactor B { input [2] x:int } "
            "deployment { instance a:A=A() instance [2] b:B=B() a.y -> b.x }",
            "connection width mismatch")

        for width in ["", "[1]", "[2]"]:
            with self.subTest(valid_width=width):
                result = self.compile(program(width, width))
                self.assertEqual(result.returncode, 0, result.stderr)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_timer_arguments_are_optional(self):
        # As in LF, a missing offset or period is zero.
        for timer, offset, period in [("t", 0, 0), ("t(10 msec)", 10000000, 0),
                                      ("t(0, 1 sec)", 0, 1000000000)]:
            with self.subTest(timer=timer):
                result = self.compile(f"reactor A {{ timer {timer} reaction(t) {{= =}} }} "
                                      "deployment { instance a:A=A() }")
                self.assertEqual(result.returncode, 0, result.stderr)
                constants = re.findall(r"arith.constant (\d+) : i64", result.stdout)
                self.assertEqual(constants[:2], [str(offset), str(period)])
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)
        self.error("reactor A { timer t(forever) } deployment { instance a:A=A() }",
                   "unsupported time expression")

    def test_stages_example(self):
        examples = EXAMPLES
        result = subprocess.run([PARSER, "--stages", str(examples / "Workers.ulf")],
                                capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stderr)
        out = result.stdout
        headers = re.findall(r"^== (\w+): ", out, re.M)
        self.assertEqual(headers, STAGES)

        def position(text):
            self.assertIn(text, out)
            return out.index(text)

        # Parents walk their children; the bank nodes expand themselves.
        calls = [position(text) for text in [
            "  Model::elaborate",
            "    Reactor Main::elaborate  (container, 3 body items)",
            "      Instantiation::elaborate  instance [3] workers: Worker  "
            "-> EXPANDED into workers_0, workers_1, workers_2",
            "      Connection::elaborate  workers.out -> sinks.inp  -> REPLACED by 3 connections",
            "    Deployment::elaborate",
            "  validate(): 0 error(s), 0 warning(s)",
            "  is_elaborated(): true",
        ]]
        self.assertEqual(calls, sorted(calls))
        expanded = out[position("== expanded:"):position("== revalidate:")]
        self.assertEqual(expanded.count("+ generated from bank `workers` (line 10)"), 3)
        self.assertIn("workers_2.out -> sinks_2.inp      ~ copy of the connection on line 12",
                      expanded)
        mlir = out[position("== emit:"):]
        self.assertEqual(mlir.count('"rflow.connect"'), 3)
        self.assertNotIn("unique_id", mlir)
        self.assertIn("// sinks_2", mlir)

        for name in STAGES:
            result = subprocess.run([PARSER, "--stage", name, str(examples / "Workers.ulf")],
                                    capture_output=True, text=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(re.findall(r"^== (\w+): ", result.stdout, re.M), [name])
            self.assertIn(result.stdout.strip(), out)

        result = subprocess.run([PARSER, "--stages", str(examples / "Groups.ulf")],
                                capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count('"rflow.connect"'), 4)
        self.assertNotIn("unique_id", result.stdout)

    def test_stages_stop_at_the_failing_stage(self):
        bad = EXAMPLES / "Bad.ulf"

        def stage(*args):
            return subprocess.run([PARSER, *args, str(bad)], capture_output=True, text=True,
                                  timeout=20, env={**os.environ, "NO_COLOR": "1"})

        # Stages before the error still run; showing source or tree succeeds.
        for name, text in [("read", "    a.o -> b.i"), ("parse", "│   └── a.o -> b.i")]:
            result = stage("--stage", name)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(text, result.stdout)
        result = stage("--stage", "validate")
        self.assertEqual(result.returncode, 1)
        self.assertIn("connection type mismatch", result.stdout)
        self.assertIn("Bad.ulf:10:14", result.stdout)
        self.assertIn("stopped here with 1 error(s)", result.stdout)
        result = stage("--stage", "expanded")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout,
                         "== expanded: not run: stopped at validate with 1 error(s) ==\n")
        result = stage("--stages")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(re.findall(r"^== (\w+): ", result.stdout, re.M), STAGES[:3])

    def test_time_parameters_and_state(self):
        deployment = " deployment { instance c:C=C() }"
        result = self.compile("reactor C(offset: time = 0, period: time = 1 sec) "
                              "{ state last: time = 10 msec; timer t(offset, period) "
                              "reaction(t) {= =} } deployment { instance c:C=C(period = 500 msec) }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('"rflow.timer"(%arg0, %arg1)', result.stdout)
        for value in ["10000000", "500000000"]:
            self.assertIn(f"arith.constant {value} : i64", result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)
        for source, expected in [
            ("reactor C(p: int = 1 sec) {}", "a time value requires the declared type `time`"),
            ("reactor C { state s: int = 1 sec; }", "a time value requires the declared type `time`"),
            ("reactor C(p: time = 5) {}", "time value `5` requires a unit"),
            ("reactor C(n: int = 1) { timer t(0, n) }", "timer `t` uses `n`, which is not a `time` parameter"),
            ("reactor C(p: time = never) {}", "unsupported time expression"),
        ]:
            with self.subTest(source=source):
                self.error(source + deployment, expected)
        message = self.error("reactor C(p: time = 1 sec) {} deployment { instance c:C=C(p = 3) }",
                             "time value `3` requires a unit")
        self.assertIn("1 error(s)", message)

    def test_reactor_uc_time_type_names(self):
        # reactor-uc defines instant_t and interval_t as int64_t.
        result = self.compile("reactor A { output o:instant_t input i:interval_t "
                              "state e:interval_t=9223372036854775807; } "
                              "deployment { instance a:A=A() instance b:A=A() a.o -> b.i }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("!rflow.output<i64[1]>", result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)
        # The backend chooses C types by width only, so unsigned would lose its sign.
        self.error("reactor A { state n:unsigned=1; } deployment { instance a:A=A() }",
                   "unsupported type for `n`: unsigned")

    def test_unsupported_types_are_shown_as_written(self):
        message = self.error("reactor A { output o:int[3] output q:int[] } "
                             "deployment { instance a:A=A() }", "unsupported type for `o`: int[3]")
        self.assertIn("unsupported type for `q`: int[]", message)

    def test_instantiation_cycles(self):
        deployment = " deployment { instance a:A=A() }"
        message = self.error("reactor A { instance a:A=A() }" + deployment,
                             "instantiation of `A` in `A` is part of a cycle: A -> A")
        self.assertIn("cannot contain itself", message)
        message = self.error(
            "reactor A { instance b:B=B() } reactor B { instance [2] a:A=A() }" + deployment,
            "instantiation of `B` in `A` is part of a cycle: A -> B -> A")
        self.assertIn("instantiation of `A` in `B` is part of a cycle: B -> A -> B", message)
        self.assertIn("2 error(s)", message)
        # Sharing a child is not a cycle.
        result = self.compile("reactor D {} reactor B { instance d:D=D() } "
                              "reactor C { instance d:D=D() } "
                              "reactor A { instance b:B=B() instance c:C=C() instance d:D=D() }"
                              + deployment)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_nested_multiport_get_port_types(self):
        # get_port must carry the child's multiport width in forwarding and reactions.
        child = "reactor B { input [2] i:int output [2] o:int } "
        for body, expected in [
            ("input [2] j:int instance b:B=B() j -> b.i", "!rflow.input<i32[2]>"),
            ("output [2] k:int instance b:B=B() b.o -> k", "!rflow.output<i32[2]>"),
            ("instance b:B=B() reaction(b.o) -> b.i {= =}", "!rflow.output<i32[2]>"),
        ]:
            with self.subTest(body=body):
                result = self.compile(
                    child + f"reactor H {{ {body} }} deployment {{ instance h:H=H() }}")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f"-> {expected}", result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_multiport_channel_pairing_and_metadata(self):
        for width in [1, 2, 3]:
            for container in ["deployment", "reactor Host"]:
                with self.subTest(width=width, container=container):
                    source = (
                        f"reactor A {{ output unused:int output [{width}] out:int }} "
                        f"reactor B {{ input unused0:int input unused1:int input [{width}] in:int }} "
                        f"{container} {{ instance x:A=A() instance y:B=B() "
                        "x.out -> y.in "
                        "x.out -> y.in after 10 msec "
                        "x.out -> y.in after 20 msec }")
                    result = self.compile(source)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    mlir = result.stdout
                    self.assertIn(f"!rflow.output<i32[{width}]>", mlir)
                    self.assertIn(f"!rflow.input<i32[{width}]>", mlir)
                    self.assertIn('output_names = ["unused", "out"]', mlir)
                    self.assertIn('input_names = ["unused0", "unused1", "in"]', mlir)

                    locations = dict(re.findall(r'(#loc\w*) = loc\("([^"\n]+)"\)', mlir))
                    instances = {}
                    for line in mlir.splitlines():
                        if '"rflow.instance"' not in line:
                            continue
                        match = re.search(
                            r'(%\w+) = "rflow.instance"\(\).*reactor_type = @(\w+).*'
                            r'loc\((#loc\w*)\)', line)
                        self.assertIsNotNone(match, line)
                        self.assertNotIn(match[1], instances)
                        instances[match[1]] = (locations[match[3]], match[2])
                    self.assertCountEqual(instances.values(), [("x", "A"), ("y", "B")])

                    # Port ordinals and channel indices are separate coordinates.
                    # Each original connection keeps its own delay.
                    channels = []
                    for line in mlir.splitlines():
                        if '"rflow.connect"' not in line:
                            continue
                        match = re.search(r'"rflow.connect"\((%\w+), (%\w+)\)', line)
                        self.assertIsNotNone(match, line)
                        attrs = dict(re.findall(r'\b(\w+) = (-?\d+) : i64', line))
                        self.assertEqual(int(attrs.get("source_bank_index", "0")), 0, line)
                        self.assertEqual(int(attrs.get("dest_bank_index", "0")), 0, line)
                        channels.append((
                            instances[match[1]][0], instances[match[2]][0],
                            int(attrs["source_port"]), int(attrs["dest_port"]),
                            int(attrs.get("source_port_index", "0")),
                            int(attrs.get("dest_port_index", "0")),
                            int(attrs.get("after", "0")),
                        ))
                        self.assertNotIn("unique_id", attrs, line)
                    self.assertEqual(channels, [
                        ("x", "y", 1, 2, channel, channel, delay)
                        for delay in [0, 10000000, 20000000]
                        for channel in range(width)
                    ])
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run(
                            [os.environ["RFLOW_OPT"], "--mlir-print-debuginfo"],
                            input=mlir, capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)
                        roundtrip = subprocess.run(
                            [os.environ["RFLOW_OPT"]], input=checked.stdout,
                            capture_output=True, text=True, timeout=20)
                        self.assertEqual(roundtrip.returncode, 0, roundtrip.stderr)

    def test_bank_elaboration_gate(self):
        message = self.error(
            "reactor A {} deployment { instance [10001] x:A=A() }",
            "bank expansion requires a fixed width")
        self.assertIn("1 error(s)", message)
        message = self.error(
            "reactor A { output o:int } reactor B { input [2] i:int } "
            "deployment { instance [2] x:A=A() instance y:B=B() x.o -> y.i }",
            "bank expansion requires two banks of equal width")
        self.assertIn("1 error(s)", message)

    def test_validation_precedes_elaboration(self):
        message = self.error(
            "reactor A {} deployment { instance [10001] x:Missing=Missing() }",
            "reactor `Missing` not found")
        self.assertNotIn("bank expansion", message)
        self.assertIn("1 error(s)", message)

    def test_bank_width_diagnostic_locations(self):
        for width, expected in [
            ("0", "unsupported width for `x`"),
            ("n", "unsupported width for `x`"),
            ("1 + 1", "unsupported width for `x`"),
            ("10001", "bank expansion requires a fixed width between 1 and 10000"),
        ]:
            with self.subTest(width=width):
                declaration = f"  instance [{width}] x:A=A()"
                source = ("reactor A {} reactor Host(n:int=2) {\n"
                          + declaration + "\n}")
                message = self.error(source, expected)
                self.assertIn(f"example.ulf:2:{declaration.index('x:A') + 1}", message)
                self.assertIn(declaration.strip(), message)
                self.assertIn("1 error(s)", message)
                if width != "10001":
                    self.assertIn("use a single positive integer width", message)
                    self.assertNotIn("bank expansion", message)

    def test_bank_connection_shape_diagnostics(self):
        for sw, dw, sp, dp, expected, columns in [
            ("[2]", "[3]", "", "", "connection width mismatch", [12]),
            ("[1]", "", "", "", "bank expansion requires two banks of equal width", [3]),
            ("", "[1]", "", "", "bank expansion requires two banks of equal width", [3]),
            ("[2]", "", "", "[2]", "bank expansion requires two banks of equal width", [3]),
            ("", "[2]", "[2]", "", "bank expansion requires two banks of equal width", [3]),
            ("[2]", "[2]", "[2]", "[3]", "bank multiport shape mismatch", [12]),
            ("[2]", "[3]", "[3]", "[2]", "bank multiport shape mismatch", [12]),
            ("[2]", "[3]", "[2]", "[2]", "bank multiport shape mismatch", [12]),
        ]:
            with self.subTest(source_bank=sw, destination_bank=dw,
                              source_port=sp, destination_port=dp):
                source = (f"reactor A {{ output {sp} o:int }}\n"
                          f"reactor B {{ input {dp} i:int }}\n"
                          "deployment {\n"
                          f"  instance {sw} x:A=A()\n"
                          f"  instance {dw} y:B=B()\n"
                          "  x.o -> y.i\n}")
                message = self.error(source, expected)
                for column in columns:
                    self.assertIn(f"example.ulf:6:{column}", message)
                self.assertIn("x.o -> y.i", message)
                self.assertIn(f"{len(columns)} error(s)", message)

    def test_bank_multiport_pairing_and_metadata(self):
        for members, width in [(1, 1), (2, 2), (3, 2)]:
            for parent in ["deployment", "reactor Host"]:
                with self.subTest(members=members, width=width, parent=parent):
                    source = (
                        f"reactor A(p:int=32) {{ output unused:int output [{width}] out:int }} "
                        f"reactor B(q:int=7) {{ input u:int input v:int input [{width}] inp:int }} "
                        f"{parent} {{ instance s:A=A() "
                        f"instance [{members}] x:A=A(p=42) instance [{members}] y:B=B() "
                        "x.out -> y.inp x.out -> y.inp after 10 msec "
                        "x.out -> y.inp after 20 msec }")
                    result = self.compile(source)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    mlir = result.stdout
                    self.assertIn(f"!rflow.output<i32[{width}]>", mlir)
                    self.assertIn(f"!rflow.input<i32[{width}]>", mlir)
                    self.assertNotIn("width =", mlir)
                    x_names = [f"x_{i}" for i in range(members)]
                    expected_parameters = {"s": ("A", [(32, "i32")])}
                    expected_parameters.update({name: ("A", [(42, "i32")]) for name in x_names})
                    expected_parameters.update({f"y_{i}": ("B", [(7, "i32")]) for i in range(members)})
                    self.assert_literal_instance_parameters(mlir, expected_parameters)
                    locations = dict(re.findall(r'(#loc\w*) = loc\("([^"\n]+)"\)', mlir))
                    instances = {}
                    for line in mlir.splitlines():
                        if '"rflow.instance"' in line:
                            match = re.search(r'(%\w+) = .* loc\((#loc\w*)\)', line)
                            self.assertIsNotNone(match, line)
                            instances[match[1]] = locations[match[2]]
                    channels = []
                    for line in mlir.splitlines():
                        if '"rflow.connect"' not in line:
                            continue
                        match = re.search(r'"rflow.connect"\((%\w+), (%\w+)\)', line)
                        self.assertIsNotNone(match, line)
                        attrs = dict(re.findall(r'\b(\w+) = (-?\d+) : i64', line))
                        self.assertEqual(int(attrs.get("source_bank_index", "0")), 0)
                        self.assertEqual(int(attrs.get("dest_bank_index", "0")), 0)
                        channels.append((instances[match[1]], instances[match[2]],
                                         int(attrs["source_port"]), int(attrs["dest_port"]),
                                         int(attrs.get("source_port_index", "0")),
                                         int(attrs.get("dest_port_index", "0")),
                                         int(attrs.get("after", "0"))))
                        self.assertNotIn("unique_id", attrs, line)
                    self.assertEqual(channels, [
                        (x_names[i], f"y_{i}", 1, 2, channel, channel, delay)
                        for delay in [0, 10000000, 20000000]
                        for i in range(members) for channel in range(width)
                    ])
                    if os.environ.get("RFLOW_OPT"):
                        for _ in range(2):
                            checked = subprocess.run(
                                [os.environ["RFLOW_OPT"], "--mlir-print-debuginfo"],
                                input=mlir, capture_output=True, text=True, timeout=20)
                            self.assertEqual(checked.returncode, 0, checked.stderr)
                            mlir = checked.stdout

    def test_bank_multiport_expansion_limit(self):
        for width in [5001, 9223372036854775807]:
            source = (f"reactor A {{ output [{width}] o:int }} "
                      f"reactor B {{ input [{width}] i:int }} "
                      "deployment { instance [2] x:A=A() instance [2] y:B=B() x.o -> y.i }")
            self.error(source, "bank connection expansion exceeds the limit of 10000")

    def test_bank_reaction_references_are_rewritten(self):
        for role, reaction, expanded in [
            ("source", "reaction(x.o)", "reaction(x_0.o, x_1.o)"),
            ("effect", "reaction(startup) -> x.i", "reaction(startup) -> x_0.i, x_1.i"),
            ("all", "reaction(x.o) => x.o -> x.i", "reaction(x_0.o, x_1.o) -> x_0.i, x_1.i"),
        ]:
            with self.subTest(role=role):
                source = ("reactor A { output o:int input i:int }\n"
                          "reactor Host {\n"
                          "  instance [2] x:A=A()\n"
                          f"  {reaction} {{= =}}\n}}\n"
                          "deployment { instance h:Host=Host() }")
                self.assertEqual(self.compile(source).returncode, 0)
                with tempfile.TemporaryDirectory() as directory:
                    path = Path(directory) / "example.ulf"
                    path.write_text(source)
                    tree = subprocess.run([PARSER, "--stage", "expanded", str(path)],
                                          capture_output=True, text=True, timeout=20)
                self.assertEqual(tree.returncode, 0, tree.stderr)
                self.assertIn(expanded, tree.stdout)
                self.assertNotIn("x.", tree.stdout)

    def test_bank_reaction_references_keep_role_checks(self):
        message = self.error(
            "reactor A { output o:int input i:int } "
            "reactor Host { instance [2] x:A=A() reaction(startup) -> x.o {= =} }",
            "input port `o` not found")
        self.assertIn("1 error(s)", message)

    def test_bank_emission_uses_independent_instances(self):
        result = self.compile(
            "reactor A { output o:int } reactor B { input i:int } "
            "deployment { instance [2] x:A=A() instance [2] y:B=B() x.o -> y.i }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count('"rflow.instance"'), 4)
        self.assertEqual(result.stdout.count('"rflow.connect"'), 2)
        self.assertNotIn("width =", result.stdout)
        self.assert_flat_channels(result.stdout, [("x_0", "y_0"), ("x_1", "y_1")])

    def assert_flat_channels(self, mlir, expected):
        # Resolve generated SSA operands via their NameLoc aliases, rather than
        # merely counting operations (wrong pairings must fail this test).
        locations = dict(re.findall(r'(#loc\w*) = loc\("([^"\n]+)"\)', mlir))
        instances = {}
        for line in mlir.splitlines():
            if '"rflow.instance"' in line:
                match = re.search(r'(%\w+) = .* loc\((#loc\w*)\)', line)
                self.assertIsNotNone(match, line)
                instances[match[1]] = locations[match[2]]
        pairs = []
        for line in mlir.splitlines():
            if '"rflow.connect"' in line:
                match = re.search(r'"rflow.connect"\((%\w+), (%\w+)\)', line)
                self.assertIsNotNone(match, line)
                pairs.append((instances[match[1]], instances[match[2]]))
                for attr in ["source_bank_index", "dest_bank_index", "source_port_index", "dest_port_index"]:
                    index = re.search(rf'\b{attr} = (\d+)', line)
                    if index:
                        self.assertEqual(index[1], "0", line)
        self.assertEqual(pairs, expected)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=mlir,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_bank_emission_preserves_parameters_ports_and_delay(self):
        result = self.compile(
            "reactor A(p:int=32) { output unused:int output o:int } "
            "reactor B(q:int=7) { input unused:int input i:int } "
            "deployment { instance [2] x:A=A(p=42) instance [2] y:B=B() "
            "x.o -> y.i after 10 msec x.o -> y.i after 20 msec }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assert_flat_channels(result.stdout, [("x_0", "y_0"), ("x_1", "y_1")] * 2)
        lines = [line for line in result.stdout.splitlines() if '"rflow.connect"' in line]
        for line, delay in zip(lines, [10000000] * 2 + [20000000] * 2):
            self.assertNotIn("unique_id", line)
            self.assertRegex(line, rf'after = {delay}\b')
            self.assertRegex(line, r'source_port = 1\b')
            self.assertRegex(line, r'dest_port = 1\b')
        self.assert_literal_instance_parameters(result.stdout, {
            "x_0": ("A", [(42, "i32")]), "x_1": ("A", [(42, "i32")]),
            "y_0": ("B", [(7, "i32")]), "y_1": ("B", [(7, "i32")]),
        })
        self.assertNotIn("width =", result.stdout)

    def assert_literal_instance_parameters(self, mlir, expected):
        # These fixtures have one instance-containing scope. Follow each operand
        # to its constant instead of counting unrelated constant definitions.
        locations = dict(re.findall(r'(#loc\w*) = loc\("([^"\n]+)"\)', mlir))
        constants = {
            value: (int(literal), ty)
            for value, literal, ty in re.findall(
                r'(%\w+) = arith.constant (-?\d+) : (i\d+)\b', mlir)
        }
        actual = {}
        for line in mlir.splitlines():
            if '"rflow.instance"' not in line:
                continue
            match = re.search(
                r'"rflow.instance"\(([^)]*)\).*reactor_type = @(\w+).*'
                r': \(([^)]*)\) -> !rflow.instance loc\((#loc\w*)\)', line)
            self.assertIsNotNone(match, line)
            operands, reactor, types, location = match.groups()
            name = locations[location]
            self.assertNotIn(name, actual)
            operands = [operand.strip() for operand in operands.split(",") if operand.strip()]
            types = [ty.strip() for ty in types.split(",") if ty.strip()]
            self.assertEqual(len(operands), len(types), line)
            values = []
            for operand, ty in zip(operands, types):
                self.assertIn(operand, constants, line)
                literal, constant_type = constants[operand]
                self.assertEqual(ty, constant_type, line)
                values.append((literal, ty))
            actual[name] = (reactor, values)
        self.assertEqual(actual, expected)

    def test_bank_parameter_operand_order_and_defaults(self):
        result = self.compile(
            "reactor A(p:int=32, q:int=7) {} "
            "deployment { instance [2] x:A=A(q=9,p=42) "
            "instance [2] y:A=A(q=11) instance single:A=A() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assert_literal_instance_parameters(result.stdout, {
            "x_0": ("A", [(42, "i32"), (9, "i32")]),
            "x_1": ("A", [(42, "i32"), (9, "i32")]),
            "y_0": ("A", [(32, "i32"), (11, "i32")]),
            "y_1": ("A", [(32, "i32"), (11, "i32")]),
            "single": ("A", [(32, "i32"), (7, "i32")]),
        })
        self.assertNotIn("width =", result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_bank_emission_in_reactor_preserves_order(self):
        source = ("reactor A(p:int=0) { output o:int } reactor B { input i:int } "
                  "reactor Host { state n:int=42; instance [2] x:A=A(p=n) "
                  "timer t(0,1 sec) instance [2] y:B=B() x.o -> y.i "
                  "reaction(t) {= unchanged_body(); =} }")
        result = self.compile(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assert_flat_channels(result.stdout, [("x_0", "y_0"), ("x_1", "y_1")])
        self.assertLess(result.stdout.index('"rflow.state"'), result.stdout.index('"rflow.instance"'))
        self.assertLess(result.stdout.index('"rflow.instance"'), result.stdout.index("rflow.timer"))
        instances = [line for line in result.stdout.splitlines() if '"rflow.instance"' in line]
        state = re.search(r'(%\w+) = "rflow.state"\([^)]*\).*loc\((#loc\w*)\)',
                          result.stdout)
        self.assertIsNotNone(state, result.stdout)
        self.assertIn(f'{state[2]} = loc("n")', result.stdout)
        for instance in instances[:2]:
            self.assertIn(f'"rflow.instance"({state[1]})', instance)
        payloads = re.findall(r'"0x([0-9A-Fa-f]+)"', result.stdout)
        self.assertTrue(any(b"unchanged_body();" in bytes.fromhex(p) for p in payloads))
        repeated = self.compile(source)
        self.assertEqual(repeated.returncode, 0, repeated.stderr)
        self.assertEqual(repeated.stdout, result.stdout)

    def test_bank_member_name_clash_is_reported(self):
        for body in ["state x_0:int=42; instance [2] x:A=A()",
                     "instance [2] x:A=A() timer x_1(0, 1 sec)",
                     "instance x_0:A=A() instance [2] x:A=A()"]:
            with self.subTest(body=body):
                result = self.compile(f"reactor A {{}} reactor Host {{ {body} }}")
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertEqual(result.stdout, "")
                self.assertIn("bank `x` generates member", result.stderr)
                self.assertIn("rename the bank `x`", result.stderr)
                self.assertNotIn("panicked", result.stderr)

    def test_width_one_and_unconnected_banks(self):
        result = self.compile("reactor A {} deployment { instance [1] x:A=A() instance [3] y:A=A() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count('"rflow.instance"'), 4)
        self.assertNotIn("width =", result.stdout)
        for name in ["x_0", "y_0", "y_1", "y_2"]:
            self.assertIn(f'loc("{name}")', result.stdout)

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
        self.error("reactor R { timer t(0,period) }", "`period`, which is not a `time` parameter")
        self.error("reactor R { state n:int={=foo()=} }", "unsupported C expression")
        self.error("reactor R { state n:Unknown=0 }", "unsupported type")
        self.error("reactor R { reaction(reset) {= =} }", "reaction reference `reset`")

    def test_missing_nested_reaction_instance(self):
        message = self.error(
            "reactor R { reaction(startup) => child.out {= =} }",
            "reactor instance `child` not found")
        self.assertIn("1 error(s)", message)

    def test_time_and_numeric_errors(self):
        self.error("reactor R { timer t(0,10 bogus) }", "time unit")
        self.error("reactor R { timer t(0,-1) }", "non-negative")
        self.error("reactor R { timer t(0,18446744073709551615 sec) }", "i64")
        self.error("reactor R { state x:int=999999999999999999999999999 }", "out of range")
        self.error("reactor R { state x:int=1.5 }", "declared type")

    def test_unsupported_code_types(self):
        # Code types are passed to MLIR verbatim, unlike ordinary LF type names.
        aliases = ["int", "int32_t", "uint32_t", "u32", "int64_t", "long",
                   "size_t", "uint64_t", "u64", "float", "double", "bool", "char"]
        declarations = [
            "reactor R {{ state value:{type}; }}",
            "reactor R(value:{type}) {{}}",
            "reactor R {{ input value:{type} }}",
            "reactor R {{ output value:{type} }}",
            "reactor R {{ logical action value:{type} }}",
        ]
        for alias in aliases:
            for declaration in declarations:
                with self.subTest(alias=alias, declaration=declaration):
                    source = declaration.format(type="{=" + alias + "=}")
                    message = self.error(source, "unsupported code type for `value`")
                    self.assertIn(f"`{alias}`", message)
                    self.assertIn("supported MLIR type", message)
                    self.assertIn("1 error(s)", message)
                    self.assertIn(f"example.ulf:1:{source.index(alias) + 1}", message)
                    self.assertNotIn("IR emission produced invalid MLIR", message)

        # Original crashes with initializers must be rejected before emission too.
        message = self.error(
            "reactor R {\n state n:{=int=}=0;\n state flag:{=bool=}=true;\n}",
            "unsupported code type for `n`")
        self.assertIn("unsupported code type for `flag`", message)
        self.assertIn("2 error(s)", message)

    def test_supported_code_types(self):
        for type_name in ["i1", "i8", "i32", "i64", "f32", "f64", "none"]:
            with self.subTest(type=type_name):
                code_type = "{= " + type_name + " =}"
                body = (f"input incoming:{code_type} output outgoing:{code_type} "
                        f"logical action a:{code_type}")
                # none remains a payload type, not a poison-initialized state.
                if type_name != "none":
                    body += f" state value:{code_type};"
                result = self.compile(f"reactor R {{ {body} }}")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f"payload_type = {type_name}", result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

        for plain, mlir_type, value in [("int", "i32", "42"), ("bool", "i1", "true"),
                                        ("double", "f64", "1.5")]:
            for parameter_type in [plain, "{=" + mlir_type + "=}"]:
                with self.subTest(parameter_type=parameter_type):
                    result = self.compile(
                        f"reactor R(p:{parameter_type}={value}) {{ "
                        f"state n:{{={mlir_type}=}}=p; state m:{plain}=n; }} "
                        "deployment { instance r:R=R() }")
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn(f"-> {mlir_type}", result.stdout)
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                 capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

        self.error("reactor R(p:{=i1=}=true) { state n:{=i32=}=p; }",
                   "initializer reference `p` has type `i1`, but expected `i32`")

    def test_pointer_types_supported(self):
        declarations = [
            "reactor R {{ state value:{type}; }}",
            "reactor R(value:{type}) {{ state copy:{type}=value; }}",
            "reactor R {{ input value:{type} }}",
            "reactor R {{ output value:{type} }}",
            "reactor R {{ logical action value:{type} }}",
        ]
        for type_name in ["int*", "int**", "int *", "int /* gap */ *",
                          "int * /* gap */ *", "char**", "none*", "{=int*=}"]:
            for declaration in declarations:
                with self.subTest(type=type_name, declaration=declaration):
                    result = self.compile(declaration.format(type=type_name))
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn("!llvm.ptr", result.stdout)
                    self.assertNotIn("Type:", result.stdout)
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                 capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_pointer_literal_initializers_rejected(self):
        for type_name in ["int*", "bool*", "double*", "char**", "{=int*=}", "{=!llvm.ptr=}"]:
            for value in ["0", "42", "-1", "true", "1.5", "{=0=}"]:
                for source in [
                    f"reactor R {{ state value:{type_name}={value}; }}",
                    f"reactor R(value:{type_name}={value}) {{}}",
                    f"reactor R(value:{type_name}) {{}} deployment {{ instance r:R=R(value={value}) }}",
                ]:
                    with self.subTest(type=type_name, value=value, source=source):
                        message = self.error(source, "literal initializer for pointer type is not supported")
                        self.assertIn("1 error(s)", message)
                        self.assertIn("integer-to-pointer conversion", message)
                        # The initializer span includes its leading '='.
                        self.assertIn(f"example.ulf:1:{source.index('=' + value) + 1}", message)

        message = self.error(
            "reactor R { state p:int*=0; state q:bool*=true; state n:int=missing; }",
            "literal initializer for pointer type is not supported")
        self.assertIn("value `missing` not found", message)
        self.assertIn("3 error(s)", message)

    def test_pointer_initializer_references(self):
        result = self.compile(
            "reactor Child(p:int*) { state value:int*=p; } "
            "reactor Host { state p:int*; state q:int*=p; instance c:Child=Child(p=q) } "
            "deployment { instance h:Host=Host() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("!llvm.ptr", result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)
        self.error("reactor R(p:int=0) { state q:int*=p; }",
                   "initializer reference `p` has type `i32`, but expected `!llvm.ptr`")

    def test_pointer_arrays_rejected(self):
        declarations = [
            "reactor R {{ state value:{type}; }}",
            "reactor R(value:{type}) {{}}",
            "reactor R {{ input value:{type} }}",
            "reactor R {{ output value:{type} }}",
            "reactor R {{ logical action value:{type} }}",
        ]
        for type_name in ["int*[2]", "char**[2]"]:
            for declaration in declarations:
                with self.subTest(type=type_name, declaration=declaration):
                    source = declaration.format(type=type_name)
                    message = self.error(source, "unsupported type for `value`")
                    self.assertIn("1 error(s)", message)
                    self.assertIn(f"example.ulf:1:{source.index('value') + 1}", message)
                    self.assertNotIn("IR emission produced invalid MLIR", message)

    def test_non_pointer_type_comments(self):
        for type_name in ["int", "int /* * ** */", "int /* pointer * example */"]:
            with self.subTest(type=type_name):
                result = self.compile(
                    f"reactor R(p:{type_name}=1) {{ state value:{type_name}=p; "
                    f"input incoming:{type_name} output outgoing:{type_name} "
                    f"logical action a:{type_name} }} "
                    "deployment { instance r:R=R() }")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("payload_type = i32", result.stdout)
                self.assertIn("-> i32", result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_reactor_local_preamble_rejected(self):
        for code in ["typedef int local_t;", "", "/* local only */"]:
            for instances in ["", " deployment { instance r:R=R() }"]:
                with self.subTest(code=code, instantiated=bool(instances)):
                    message = self.error(
                        "reactor R { preamble {=" + code + "=} }" + instances,
                        "reactor-local preamble in `R` is not supported")
                    self.assertIn("1 error(s)", message)
                    self.assertIn("silently discarded", message)

        # Keep both source locations and unrelated errors; emit no partial MLIR.
        first = " preamble {=typedef int first_t;=}"
        second = " preamble {=typedef int other_t;=}"
        source = ("preamble {=typedef int global_t;=}\n"
                  "reactor Child {\n" + first + "\n" + second + "\n"
                  " state n:int=missing;\n}\n"
                  "reactor Host { instance child:Child=Child() }\n")
        message = self.error(source, "reactor-local preamble in `Child` is not supported")
        self.assertIn(f"example.ulf:3:{first.index('typedef') + 1}", message)
        self.assertIn(f"example.ulf:4:{second.index('typedef') + 1}", message)
        self.assertIn("value `missing` not found", message)
        self.assertIn("3 error(s)", message)

    def test_module_preambles_preserved(self):
        codes = ["typedef int first_t;", "typedef int other_t;"]
        result = self.compile(
            "\n".join("preamble {= " + code + " =}" for code in codes)
            + "\nreactor R {} deployment { instance r:R=R() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count('"rflow.preamble"'), 2)
        for i in range(2):
            self.assertIn(f'sym_name = "preamble{i}"', result.stdout)
        # Check the actual code bytes, not only that preamble operations exist.
        resources = [bytes.fromhex(hex_data) for hex_data in
                     re.findall(r'"0x([0-9a-fA-F]+)"', result.stdout)]
        for code in codes:
            self.assertTrue(any(data.endswith(code.encode()) for data in resources),
                            result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_none_state_type_rejected(self):
        for type_name in ["none", "{=none=}"]:
            for initializer in ["", "=0", "=true"]:
                with self.subTest(type=type_name, initializer=initializer):
                    line = f" state value:{type_name}{initializer};"
                    message = self.error("reactor R {\n" + line + "\n}",
                                         "state `value` cannot use type `none`")
                    self.assertIn(f"example.ulf:2:{line.index('value') + 1}", message)
                    self.assertIn("1 error(s)", message)
                    self.assertNotIn("llvm.mlir.poison", message)
                    self.assertNotIn("IR emission produced invalid MLIR", message)

        message = self.error("reactor R { state value:none=missing; state other:none; }",
                             "state `value` cannot use type `none`")
        self.assertIn("value `missing` not found", message)
        self.assertIn("state `other` cannot use type `none`", message)
        self.assertIn("3 error(s)", message)

    def test_none_payloads_and_value_states(self):
        for payload_type in ["none", "{=none=}"]:
            with self.subTest(payload_type=payload_type):
                result = self.compile(
                    f"reactor R {{ input incoming:{payload_type} output outgoing:{payload_type} "
                    f"logical action a:{payload_type} state count:int; state ready:bool; "
                    "state initialized:int=42; }")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("payload_type = none", result.stdout)
                self.assertIn("!rflow.input<none", result.stdout)
                self.assertIn("!rflow.output<none", result.stdout)
                self.assertEqual(result.stdout.count('"rflow.state"'), 3)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_syntax(self):
        self.error("target uC { platform: Native } main reactor {}", "syntax error")
        self.error("reactor R { timer t(10 msec, ) }", "syntax error")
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

    def test_reaction_local_reference_roles(self):
        kinds = {
            "p": "parameter", "s": "state variable", "inp": "input port",
            "out": "output port", "t": "timer", "a": "action", "child": "reactor instance",
        }
        allowed = {"source": {"inp", "t", "a"}, "observer": {"inp", "t", "a"}, "effect": {"out", "a"}}
        forms = {"source": "reaction({name})", "observer": "reaction(startup) => {name}", "effect": "reaction(startup) -> {name}"}
        prefix = ("reactor Child { input inp:int output out:int }\n"
                  "reactor Host(p:int=1) { state s:int=0; input inp:int output out:int "
                  "timer t(0, 1 sec) logical action a:int instance child:Child=Child()\n")
        for role, form in forms.items():
            for name, kind in kinds.items():
                with self.subTest(role=role, name=name):
                    source = prefix + form.format(name=name) + " {= =}\n} deployment { instance h:Host=Host() }"
                    if name in allowed[role]:
                        result = self.compile(source)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertNotIn("panicked", result.stderr)
                        if os.environ.get("RFLOW_OPT"):
                            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                     capture_output=True, text=True, timeout=20)
                            self.assertEqual(checked.returncode, 0, checked.stderr)
                    else:
                        message = self.error(source, f"{kind} `{name}` cannot be used as a reaction {role}")
                        self.assertIn("example.ulf:3:", message)
                        self.assertIn("1 error(s)", message)
                        self.assertIn("help:", message)
                        self.assertNotIn("elaboration produced", message)

    def test_reaction_child_reference_roles(self):
        forms = {"source": "reaction(c.{port})", "observer": "reaction(startup) => c.{port}", "effect": "reaction(startup) -> c.{port}"}
        for role, form in forms.items():
            for port in ["inp", "out"]:
                with self.subTest(role=role, port=port):
                    source = ("reactor Child { input inp:int output out:int } "
                              "reactor Host { instance c:Child=Child() " + form.format(port=port) + " {= =} }")
                    expected_port = "inp" if role == "effect" else "out"
                    if port == expected_port:
                        result = self.compile(source)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertIn('"rflow.get_port"', result.stdout)
                    else:
                        self.error(source, f"{'input' if role == 'effect' else 'output'} port `{port}` not found")

    def test_reaction_role_errors_are_independent_of_type_errors(self):
        message = self.error(
            "reactor R { output x:Unknown reaction(x) {= =} }",
            "output port `x` cannot be used as a reaction source")
        self.assertIn("unsupported type", message)
        self.assertIn("2 error(s)", message)
        # A valid category with an invalid payload only reports the payload error.
        message = self.error("reactor R { input x:Unknown reaction(x) {= =} }", "unsupported type")
        self.assertNotIn("cannot be used", message)
        self.assertIn("1 error(s)", message)

    def test_reaction_roles_collect_errors_and_keep_scope(self):
        message = self.error(
            "reactor R(p:int=1) { state s:int=0; input inp:int output out:int "
            "reaction(s) => p -> inp {= =} reaction(out) {= =} }",
            "state variable `s` cannot be used as a reaction source")
        for detail in ["parameter `p` cannot be used as a reaction observer",
                       "input port `inp` cannot be used as a reaction effect",
                       "output port `out` cannot be used as a reaction source", "4 error(s)"]:
            self.assertIn(detail, message)
        # Same spelling in different scopes has different roles; reaction symbols
        # must not replace lexical declarations with the same spelling.
        result = self.compile(
            "reactor R { input x:int reaction x(x) {= =} } "
            "reactor S { output x:int reaction x(startup) -> x {= =} }")
        self.assertEqual(result.returncode, 0, result.stderr)
        # As in LF, reactions and connections may precede what they refer to,
        # in reactors and in the deployment.
        result = self.compile(
            "reactor A { input i:int output o:int } "
            "reactor R { reaction(t, x.o) -> x.i {= =} x.o -> y.i "
            "timer t(0, 1 sec) instance x:A=A() instance y:A=A() } "
            "deployment { r.o -> s.i instance r:A=A() instance s:A=A() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        # Only reactions and connections: initializers see earlier values only.
        self.error("reactor R { state a:int=b; state b:int=1; }", "value `b` not found")
        # Diagnostics of a deferred reaction stay in source order.
        message = self.error("reactor R { reaction(nope) {= =} state s:int=missing; }", "not found")
        self.assertLess(message.index("`nope`"), message.index("`missing`"))

    def test_reaction_missing_reference_suggests_eligible_names(self):
        message = self.error(
            "reactor R { input count:int state counz:int=0; reaction(startup) => counx {= =} }", "reaction reference `counx` not found")
        self.assertIn("did you mean `count`", message)
        self.assertNotIn("did you mean `counz`", message)
        self.assertNotIn("counz", message.split("help:", 1)[1])
        message = self.error(
            "reactor R { input incoming:int output outgoing:int reaction(startup) -> missing {= =} }",
            "reaction reference `missing` not found")
        help_text = message.split("help:", 1)[1]
        self.assertIn("outgoing", help_text)
        self.assertNotIn("incoming", help_text)

    def test_reaction_and_duplicates(self):
        self.error("reactor R { reaction(missing) {= =} }", "reaction reference")
        self.error("reactor R {} reactor R {}", "duplicate reactor")
        self.error("reactor R { state x:int=0; state x:int=1; }", "duplicate declaration")

    def test_duplicate_reaction_names(self):
        duplicate = " reaction on_event(shutdown) {= =}"
        for instances in ["", " deployment { instance r:R=R() }"]:
            with self.subTest(instantiated=bool(instances)):
                source = ("reactor R {\n reaction on_event(startup) {= =}\n"
                          + duplicate + "\n}" + instances)
                message = self.error(source, "duplicate reaction `on_event` in reactor `R`")
                self.assertIn(f"example.ulf:3:{duplicate.index('on_event') + 1}", message)
                self.assertIn("1 error(s)", message)
                self.assertIn("unique reaction name", message)

        # Name errors must not hide invalid references in the same reaction.
        message = self.error(
            "reactor R { reaction x(startup) {= =} reaction x(missing) {= =} }",
            "duplicate reaction `x` in reactor `R`")
        self.assertIn("reaction reference `missing` not found", message)
        self.assertIn("2 error(s)", message)

        # Report each declaration after the first, and continue into other reactors.
        message = self.error(
            "reactor R { reaction x(startup) {= =} reaction x(shutdown) {= =} "
            "reaction x(startup) {= =} } "
            "reactor S { reaction y(startup) {= =} reaction y(shutdown) {= =} }",
            "duplicate reaction `x` in reactor `R`")
        self.assertIn("duplicate reaction `y` in reactor `S`", message)
        self.assertIn("3 error(s)", message)

    def test_reaction_name_scopes(self):
        sources = [
            "reactor R { reaction same(startup) {= =} } "
            "reactor S { reaction same(startup) {= =} } "
            "deployment { instance r:R=R() instance s:S=S() }",
            "reactor R { reaction first(startup) {= =} reaction second(shutdown) {= =} }",
            "reactor R { reaction(startup) {= =} reaction(shutdown) {= =} }",
            "reactor R { state x:int=0; reaction x(startup) {= =} state y:int=x; }",
        ]
        for source in sources:
            with self.subTest(source=source):
                result = self.compile(source)
                self.assertEqual(result.returncode, 0, result.stderr)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_synthetic_reaction_names(self):
        cases = [
            ("reaction reaction1(startup) {= =} reaction(shutdown) {= =}",
             ["reaction1", "reaction2"]),
            ("reaction(startup) {= =} reaction reaction0(shutdown) {= =} "
             "reaction(startup) {= =}", ["reaction1", "reaction0", "reaction3"]),
            ("reaction reaction2(startup) {= =} reaction reaction3(shutdown) {= =} "
             "reaction(startup) {= =} reaction(shutdown) {= =}",
             ["reaction2", "reaction3", "reaction4", "reaction5"]),
            ("reaction named(startup) {= =} reaction(shutdown) {= =} "
             "reaction(startup) {= =}", ["named", "reaction1", "reaction2"]),
            # SSA value names do not reserve reaction symbols.
            ("state reaction0:int=0; reaction(startup) {= =} "
             "state copied:int=reaction0;", ["reaction0"]),
        ]
        for body, expected in cases:
            with self.subTest(body=body):
                # Each reactor allocates names independently, even in one module.
                source = f"reactor R {{ {body} }} reactor S {{ {body} }}"
                previous = None
                for _ in range(2):
                    result = self.compile(source)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    names = []
                    for line in result.stdout.splitlines():
                        if '"rflow.reaction"' in line:
                            names.extend(re.findall(r'sym_name = "([^"]+)"', line))
                    self.assertEqual(names, expected + expected, result.stdout)
                    if previous is not None:
                        self.assertEqual(result.stdout, previous)
                    previous = result.stdout
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                 capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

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

    def test_builtin_trigger_prefix_identifiers(self):
        for prefix in ["startup", "shutdown"]:
            for suffix in ["_value", "Value", "2"]:
                name = prefix + suffix
                with self.subTest(name=name):
                    result = self.compile(
                        f"reactor R {{ input {name}:int reaction({name}) {{= =}} }}")
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn(f'sources = ["{name}"]', result.stdout)
                    self.assertNotIn('"rflow.startup"', result.stdout)
                    self.assertNotIn('"rflow.shutdown"', result.stdout)
                    if os.environ.get("RFLOW_OPT"):
                        checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                                 capture_output=True, text=True, timeout=20)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

                    # A missing prefixed name is a reference error, not a syntax error.
                    line = f" reaction({name}) {{= =}}"
                    message = self.error("reactor R {\n" + line + "\n}",
                                         f"reaction reference `{name}` not found")
                    self.assertNotIn("syntax error", message)
                    self.assertIn("1 error(s)", message)
                    self.assertIn(f"example.ulf:2:{line.index(name) + 1}", message)

    def test_builtin_trigger_boundaries(self):
        for sources in ["startup, shutdown, startup_value, shutdown_value",
                        "startup /* comment */, shutdown\n, startup_value, shutdown_value",
                        "startup, shutdown, startup_value, shutdown_value /* comment */"]:
            with self.subTest(sources=sources):
                result = self.compile(
                    "reactor R { input startup_value:int input shutdown_value:int "
                    f"reaction({sources}) {{= =}} }}")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.count('"rflow.startup"'), 1)
                self.assertEqual(result.stdout.count('"rflow.shutdown"'), 1)
                self.assertIn('sources = ["startup", "shutdown", "startup_value", "shutdown_value"]',
                              result.stdout)
                if os.environ.get("RFLOW_OPT"):
                    checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                             capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)

        # The keyword is atomic: whitespace/comments cannot join it to an identifier.
        for sources in ["startup value", "shutdown /* gap */ value"]:
            with self.subTest(invalid_sources=sources):
                self.error(f"reactor R {{ reaction({sources}) {{= =}} }}", "syntax error")

    def test_valid_boolean_and_parameter_prefix(self):
        result = self.compile("reactor R(trueValue:int=4) { state x:int=trueValue state ok:bool=True reaction(startup) {= =} } deployment { instance r:R=R() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("arith.constant true", result.stdout)

    def test_unsupported_lf_fixtures(self):
        for filename, message in [
            ("ArrayState.ulf", "syntax error"),
        ]:
            with self.subTest(filename=filename):
                self.error((Path(__file__).parent / "fixtures" / filename).read_text(), message)

    def test_one_shot_timer_fixture(self):
        result = self.compile((Path(__file__).parent / "fixtures" / "Shutdown.ulf").read_text())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('arith.constant 10000000 : i64', result.stdout)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_local_to_local_connection_rejected(self):
        prefix = "reactor R { input x:int output y:int\n"
        for suffix in ["", " after 10 msec"]:
            with self.subTest(suffix=suffix):
                message = self.error(prefix + "x -> y" + suffix + "\n} deployment { instance r:R=R() }",
                                     "local-to-local connection `x -> y` is not supported")
                self.assertIn("1 error(s)", message)
                self.assertIn("example.ulf:2:6", message)
                self.assertIn("child instance port", message)
        message = self.error(prefix + "x -> missing after -1\n}", "local-to-local connection")
        self.assertIn("output port `missing` not found", message)
        self.assertIn("non-negative", message)
        self.assertIn("3 error(s)", message)

    def test_forwarding_shape_diagnostics_before_elaboration(self):
        for connection in ["p -> c.inp", "c.out -> p"]:
            parent_kind = "input" if connection.startswith("p") else "output"
            for width, ty, expected in [
                ("", "bool", ["payload types differ"]),
                ("[2]", "int", ["widths differ"]),
                ("[2]", "bool", ["widths differ", "payload types differ"]),
            ]:
                with self.subTest(connection=connection, width=width, ty=ty):
                    source = (f"reactor Child {{ input {width} inp:{ty} output {width} out:{ty} }}\n"
                              f"reactor Host {{ {parent_kind} p:int instance c:Child=Child()\n"
                              f"{connection}\n}}")
                    message = self.error(source, "forwarding endpoint")
                    for detail in expected:
                        self.assertIn(detail, message)
                    self.assertIn("`p`", message)
                    self.assertIn("`c.inp`" if parent_kind == "input" else "`c.out`", message)
                    self.assertIn("example.ulf:3:", message)
                    self.assertIn(f"{len(expected)} error(s)", message)
                    self.assertNotIn("elaboration produced", message)
                    self.assertNotIn("IR emission produced invalid MLIR", message)
                    self.assertIn("help:", message)

    def test_forwarding_shape_errors_are_independent(self):
        # One invalid payload should not suppress the independently known width.
        source = ("reactor Child { input [2] inp:int } "
                  "reactor Host { input p:Unknown instance c:Child=Child() p -> c.inp }")
        message = self.error(source, "unsupported type")
        self.assertIn("forwarding endpoint widths differ", message)
        self.assertNotIn("payload types differ", message)
        self.assertIn("2 error(s)", message)
        # Likewise, an invalid width should not suppress a known type mismatch.
        source = ("reactor Child { input inp:bool } "
                  "reactor Host { input [0] p:int instance c:Child=Child() p -> c.inp }")
        message = self.error(source, "unsupported width")
        self.assertIn("forwarding endpoint payload types differ", message)
        self.assertNotIn("widths differ", message)
        self.assertIn("2 error(s)", message)

    def test_forwarding_missing_endpoint_does_not_cascade(self):
        for connection, expected in [
            ("missing -> c.inp", "input port `missing` not found"),
            ("p -> missing.inp", "reactor instance `missing` not found"),
            ("p -> c.missing", "input port `missing` not found"),
            ("c.missing -> q", "output port `missing` not found"),
            ("c.out -> missing", "output port `missing` not found"),
        ]:
            with self.subTest(connection=connection):
                message = self.error(
                    "reactor Child { input [2] inp:bool output [2] out:bool } "
                    "reactor Host { input p:int output q:int instance c:Child=Child() "
                    + connection + " }", expected)
                self.assertNotIn("forwarding endpoint", message)
                self.assertIn("1 error(s)", message)

    def test_forwarding_supported_shape_matrix(self):
        for width in ["", "[1]", "[2]"]:
            for ty in ["int", "bool", "double", "none", "int*"]:
                with self.subTest(width=width, ty=ty):
                    result = self.compile(
                        f"reactor Child {{ input {width} inp:{ty} output {width} out:{ty} }} "
                        f"reactor Host {{ input {width} p:{ty} output {width} q:{ty} "
                        "instance c:Child=Child() p -> c.inp c.out -> q } "
                        "deployment { instance h:Host=Host() }")
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout.count('"rflow.port_forward"'), 2)

    def test_parent_child_port_forwarding(self):
        result = self.compile(
            "reactor Child { input x:int output y:int } "
            "reactor Host { input x:int output y:int instance c:Child=Child() "
            "x -> c.x c.y -> y } deployment { instance h:Host=Host() }")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count('"rflow.port_forward"'), 2)
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"]], input=result.stdout,
                                     capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_contained_ports(self):
        source = (Path(__file__).parent / "fixtures" / "ContainedPorts.ulf").read_text()
        result = self.compile(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        mlir = result.stdout
        locations = dict(re.findall(r'(#loc\w*) = loc\("([^"\n]+)"\)', mlir))
        instances = {}
        for reactor_type, name in [("Out", "producer"), ("In", "consumer")]:
            lines = [line for line in mlir.splitlines()
                     if '"rflow.instance"' in line and f'reactor_type = @{reactor_type}' in line]
            self.assertEqual(len(lines), 1, mlir)
            match = re.search(r'(%\w+) = .*loc\((#loc\w*)\)', lines[0])
            self.assertIsNotNone(match, lines[0])
            self.assertEqual(locations[match[2]], name)
            instances[name] = match[1]

        ports = {}
        lines = [line for line in mlir.splitlines() if '"rflow.get_port"' in line]
        self.assertEqual(len(lines), 2, mlir)
        for line in lines:
            match = re.search(r'(%\w+) = "rflow.get_port"\((%\w+)\).*loc\((#loc\w*)\)', line)
            self.assertIsNotNone(match, line)
            name = locations[match[3]]
            self.assertIn(name, ["producer.out", "consumer.in"])
            self.assertNotIn(name, ports)
            ports[name] = match[1]
            instance, port = name.split(".")
            self.assertEqual(match[2], instances[instance])
            self.assertRegex(line, r'\bport = 0 : i64')
            self.assertIn(f'port_name = "{port}"', line)
            self.assertEqual("isoutput" in line, instance == "producer")
            direction = "output" if instance == "producer" else "input"
            self.assertRegex(line, rf'-> !rflow\.{direction}<i32(?:\[1\])?>')

        reactions = [line for line in mlir.splitlines()
                     if '"rflow.reaction"' in line and 'sources = ["producer.out"]' in line]
        self.assertEqual(len(reactions), 1, mlir)
        self.assertIn(f'"rflow.reaction"({ports["producer.out"]}, {ports["consumer.in"]})', reactions[0])
        self.assertIn('effects = ["consumer.in"]', reactions[0])
        self.assertIn('observers = []', reactions[0])
        self.assertIn('operand_segment_sizes = array<i32: 1, 0, 1>', reactions[0])
        if os.environ.get("RFLOW_OPT"):
            checked = subprocess.run([os.environ["RFLOW_OPT"], "--mlir-print-debuginfo"],
                                     input=mlir, capture_output=True, text=True, timeout=20)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            roundtrip = subprocess.run([os.environ["RFLOW_OPT"]], input=checked.stdout,
                                       capture_output=True, text=True, timeout=20)
            self.assertEqual(roundtrip.returncode, 0, roundtrip.stderr)

    def test_annotation_width_and_suggestion(self):
        self.error("reactor R { @max_pending_events(0) logical action a:int }", "positive integer")
        self.error("reactor R { input [0] x:int }", "unsupported width")
        text = self.error("reactor R { input count:int reaction(startup) => counx {= =} }", "counx")
        self.assertIn("did you mean `count`", text)
        self.error("reactor R { input x:int output x:int }", "duplicate declaration")

    # Examples in test/ulf that are not valid uLF, with the reason.
    INVALID_EXAMPLES = {
        "Connections.ulf": "port index in a connection, `r1.out[10] -> r2.in`",
        "FilterChain.ulf": "`main reactor` instead of `deployment`",
        "Foobar.ulf": "`main reactor` instead of `deployment`",
        "FullyConnected.ulf": "`main reactor` instead of `deployment`",
        "UCDrone.ulf": "unsupported type `F64Vec`",
    }

    def test_existing_examples(self):
        paths = sorted((ROOT / "test/ulf").glob("*.ulf"))
        self.assertGreater(len(paths), len(self.INVALID_EXAMPLES))
        for path in paths:
            with self.subTest(path=path.name):
                result = subprocess.run([PARSER, str(path)], capture_output=True, text=True, timeout=20)
                if path.name in self.INVALID_EXAMPLES:
                    self.assertNotEqual(result.returncode, 0,
                                        "now parses; remove it from INVALID_EXAMPLES")
                    continue
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("rflow.reactor", result.stdout)
                opt = os.environ.get("RFLOW_OPT")
                if opt:
                    checked = subprocess.run([opt], input=result.stdout, capture_output=True, text=True, timeout=20)
                    self.assertEqual(checked.returncode, 0, checked.stderr)


if __name__ == "__main__":
    unittest.main()
