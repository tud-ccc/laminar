"""Opt-in C integration regression; requires a local ReactorUC checkout.

RFLOW_PARSER=/path/ulf-parser RFLOW_OPT=/path/rflow-opt \
RFLOW_TRANSLATE=/path/rflow-translate REACTOR_UC=/path/reactor-uc \
python3 test/Target/ReactorUC/test_bank_multiport.py -v
"""

import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[3]


class ReactorUCIntegration(unittest.TestCase):
    def run_command(self, args, cwd, **kwargs):
        result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                                timeout=120, **kwargs)
        self.assertEqual(result.returncode, 0,
                         f"{args}\n{result.stdout}\n{result.stderr}")
        return result.stdout

    def compile_and_run(self, source, inspect=None, transform=None):
        with tempfile.TemporaryDirectory(prefix="rflow-reactoruc-") as directory:
            cwd = Path(directory)
            (cwd / "input.ulf").write_text(source)
            mlir = self.run_command([os.environ["RFLOW_PARSER"], "input.ulf"], cwd)
            checked = self.run_command(
                [os.environ["RFLOW_OPT"], "--mlir-print-debuginfo"], cwd, input=mlir)
            if transform:
                checked = transform(checked)
            (cwd / "input.mlir").write_text(checked)
            self.run_command([os.environ["RFLOW_TRANSLATE"], "input.mlir",
                              "--emit-reactor-uc"], cwd)
            generated = cwd / "src-gen" / "deployment"
            if inspect:
                inspect(generated)
            (generated / "reactor-uc").symlink_to(Path(os.environ["REACTOR_UC"]).resolve(),
                                                 target_is_directory=True)
            # The local runtime's Connection_register_downstream DEBUG message
            # has four format placeholders but two arguments. Avoid that UB
            # without modifying the runtime or generated sources.
            self.run_command(["cmake", "-S", str(generated), "-B", "build", "-G", "Ninja",
                              "-DBUILD_LF_TESTS=OFF",
                              "-DCMAKE_C_FLAGS=-DLF_LOG_LEVEL_CONN=LF_LOG_LEVEL_INFO"], cwd)
            self.run_command(["cmake", "--build", "build", "-j2"], cwd)
            result = subprocess.run([str(cwd / "build" / "Main")], cwd=cwd,
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return result.stdout

    def test_bank_multiport(self):
        fixture = (ROOT / "test/ulf/BankMultiport.ulf").read_text()
        for delayed in [True, False]:
            with self.subTest(delayed=delayed):
                source = fixture if delayed else fixture.replace(" after 10 msec", "")

                def inspect(generated):
                    main_h = (generated / "Main/Main.h").read_text()
                    main_c = (generated / "Main/Main.c").read_text()
                    sender_h = (generated / "Main/Sender.h").read_text()
                    sender_c = (generated / "Main/Sender.c").read_text()
                    receiver_c = (generated / "Main/Receiver.c").read_text()
                    kind = "DELAYED" if delayed else "LOGICAL"
                    for member in range(2):
                        self.assertIn(f"LF_DEFINE_CHILD_OUTPUT_ARGS(x_{member}, out, 1, 2);", main_c)
                        self.assertIn(f"LF_DEFINE_CHILD_INPUT_ARGS(y_{member}, inp, 1, 2);", main_c)
                        for channel in range(2):
                            # One connection object per rflow.connect (one per channel).
                            conn = f"conn_x_{member}_out_{2 * member + channel}"
                            self.assertIn(f"LF_{kind}_CONNECTION_INSTANCE(Reactor_Main, {conn}, 1, 1);", main_h)
                            if delayed:
                                self.assertIn(f"LF_INITIALIZE_DELAYED_CONNECTION(Reactor_Main, {conn}, 10000000, 1, 1);", main_c)
                            self.assertIn(f"&self->{conn}[0][0], (Port *) &self->x_{member}[0].out[{channel}],(Port *) &self->y_{member}[0].inp[{channel}]", main_c)
                    self.assertEqual(main_c.count("    lf_connect("), 4)
                    self.assertIn("LF_SCOPE_MULTIPORT(Reactor_Sender, out);", sender_c)
                    self.assertIn("LF_SCOPE_MULTIPORT(Reactor_Receiver, inp);", receiver_c)
                    self.assertIn("LF_DEFINE_REACTION_STRUCT(Reactor_Sender, reaction0, 2);", sender_h)
                    self.assertIn("LF_PORT_REGISTER_SOURCE(self->out, self->reaction0, 2);", sender_c)
                    self.assertIn("LF_PORT_REGISTER_EFFECT(self->inp, self->reaction0, 2);", receiver_c)

                output = self.compile_and_run(source, inspect)
                self.assertIn("RECEIVED member=0 channels=0,1", output)
                self.assertIn("RECEIVED member=1 channels=100,101", output)
                self.assertEqual(output.count("RECEIVER PASSED"), 2)

    def test_scalar_ports(self):
        source = """
reactor Sender {
    output out:int
    reaction(startup) -> out {= lf_set(out, 42); =}
}
reactor Receiver {
    input inp:int
    state received:int=0;
    reaction(inp) {= validate(inp->value == 42); self->received++; =}
    reaction(shutdown) {= validate(self->received == 1); printf("SCALAR PASSED\\n"); =}
}
reactor Main {
    instance x:Sender=Sender()
    instance y:Receiver=Receiver()
    x.out -> y.inp
}
deployment { instance main:Main=Main() }
"""
        for members in [1, 2]:
            with self.subTest(members=members):
                program = source if members == 1 else source.replace(
                    "instance x:", "instance [2] x:").replace("instance y:", "instance [2] y:")
                self.assertEqual(self.compile_and_run(program).count("SCALAR PASSED"), members)


    def test_time_parameters(self):
        # Time parameters are i64 nanoseconds; the instance overrides both defaults.
        source = """
reactor Clock(offset: time = 0, period: time = 1 sec) {
    state count:int=0;
    timer t(offset, period)
    reaction(t) {=
        validate(self->period == MSEC(100));
        validate(env->get_elapsed_logical_time(env) == self->offset + self->count * self->period);
        if (++self->count == 3) { env->request_shutdown(env); }
    =}
    reaction(shutdown) {= validate(self->count == 3); printf("TIME PASSED\\n"); =}
}
reactor Main {
    instance c:Clock=Clock(offset = 20 msec, period = 100 msec)
}
deployment { instance main:Main=Main() }
"""
        self.assertIn("TIME PASSED", self.compile_and_run(source))

    def test_zero_period_fires_once(self):
        # A period of zero, written, omitted or passed in, fires once at the offset.
        # Without the fix the timers reschedule every microstep and the run times out.
        source = """
reactor Once(period: time = 1 sec) {
    timer p(5 msec, period)
    reaction(p) {= validate(env->get_elapsed_logical_time(env) == MSEC(5)); printf("P\\n"); =}
}
reactor Main {
    timer t(0, 0)
    timer u(10 msec)
    instance o:Once=Once(period = 0)
    reaction(t) {= validate(env->get_elapsed_logical_time(env) == 0); printf("T\\n"); =}
    reaction(u) {= validate(env->get_elapsed_logical_time(env) == MSEC(10)); printf("U\\n"); =}
}
deployment { instance main:Main=Main() }
"""
        lines = [l for l in self.compile_and_run(source).splitlines() if l in ("P", "T", "U")]
        self.assertEqual(lines, ["T", "P", "U"])

    def test_forward_references(self):
        # Reactions and connections before the declarations they use, as LF allows.
        source = """
reactor A {
    input i: int
    output o: int
    reaction(i) -> o {= lf_set(o, i->value + 1); =}
}
reactor Main {
    reaction(go) -> x.i {= lf_set(x.i, 40); =}
    reaction(y.o) {= printf("FORWARD %d\\n", y.o->value); =}
    x.o -> y.i
    timer go(0)
    instance x: A = A()
    instance y: A = A()
}
deployment { instance main: Main = Main() }
"""
        self.assertIn("FORWARD 42", self.compile_and_run(source))

    def test_c_type_names(self):
        # instant_t and interval_t are int64_t in reactor-uc.
        source = """
reactor Sender {
    output out:instant_t
    reaction(startup) -> out {= lf_set(out, env->get_logical_time(env)); =}
}
reactor Receiver {
    input inp:instant_t
    state elapsed:interval_t=0;
    reaction(inp) {=
        validate(inp->value == env->get_logical_time(env));
        validate(sizeof(inp->value) == 8 && sizeof(self->elapsed) == 8);
        printf("C TYPES PASSED\\n");
    =}
}
reactor Main {
    instance x:Sender=Sender()
    instance y:Receiver=Receiver()
    x.out -> y.inp
}
deployment { instance main:Main=Main() }
"""
        self.assertIn("C TYPES PASSED", self.compile_and_run(source))

    def test_bank_to_bank(self):
        source = """
reactor Worker {
  output out: int
  reaction(startup) -> out {= lf_set(out, 42); =}
}
reactor Sink {
  input inp: int
  reaction(inp) {= printf("got %d\\n", inp->value); =}
}
reactor Main {
  instance [3] workers: Worker = Worker()
  instance [3] sinks: Sink = Sink()
  workers.out -> sinks.inp
}
deployment { instance main: Main = Main() }
"""
        self.assertEqual(self.compile_and_run(source).count("got 42"), 3)

    def test_connection_objects(self):
        # a.out feeds a logical and a delayed connection.
        source = """
reactor W {
  output out: int
  output [2] many: int
  reaction(startup) -> out, many {= lf_set(out, 1); lf_set(many[0], 2); lf_set(many[1], 3); =}
}
reactor S {
  input in: int
  input [2] many: int
  reaction(in, many) {= =}
}
reactor Main {
  instance a: W = W()
  instance b: S = S()
  instance c: S = S()
  a.out -> b.in
  a.out -> c.in after 10 msec
  a.many -> b.many
}
deployment { instance main: Main = Main() }
"""

        def inspect(generated):
            header = (generated / "Main/Main.h").read_text()
            # One reactor-uc connection object per rflow.connect.
            self.assertEqual(re.findall(r"DEFINE_(\w+)_CONNECTION_STRUCT\(Reactor_Main, +(\w+),", header),
                             [("LOGICAL", "conn_a_out_0"), ("DELAYED", "conn_a_out_1"),
                              ("LOGICAL", "conn_a_many_2"), ("LOGICAL", "conn_a_many_3")])
            self.assertIn("LF_CHILD_OUTPUT_CONNECTIONS(a, out, 1, 1, 2);", header)
            self.assertIn("LF_CHILD_OUTPUT_CONNECTIONS(a, many, 1, 2, 1);", header)

        self.compile_and_run(source, inspect)

    def test_fan_out(self):
        # One output to several inputs, with and without delay, scalar and
        # multiport. Each rflow.connect is one ordinary connection; the source
        # channel reserves one slot per outgoing connect.
        source = """
reactor W {
    output out: int
    output [2] many: int
    reaction(startup) -> out, many {= lf_set(out, 1); lf_set(many[0], 2); lf_set(many[1], 3); =}
}
reactor S {
    input inp: int
    input [2] many: int
    state got:int=0;
    reaction(inp) {= validate(inp->value == 1); self->got++; =}
    reaction(many) {= validate(many[0]->value == 2 && many[1]->value == 3); self->got++; =}
    reaction(shutdown) {= validate(self->got == 2); printf("FAN-OUT PASSED\\n"); =}
}
reactor Main {
    instance a: W = W()
    instance b: S = S()
    instance c: S = S()
    a.out -> b.inp
    a.out -> c.inp after 10 msec
    a.many -> b.many
    a.many -> c.many
}
deployment { instance main: Main = Main() }
"""

        def inspect(generated):
            header = (generated / "Main/Main.h").read_text()
            self.assertIn("LF_CHILD_OUTPUT_CONNECTIONS(a, out, 1, 1, 2);", header)
            self.assertIn("LF_CHILD_OUTPUT_CONNECTIONS(a, many, 1, 2, 2);", header)

        self.assertEqual(self.compile_and_run(source, inspect).count("FAN-OUT PASSED"), 2)

    def test_reaction_child_ports(self):
        # A parent reaction reads and writes ports of its children: members of
        # a bank (rewritten by elaboration into x_0, x_1) and a multiport of a
        # scalar child, as effect, source and observer.
        source = """
reactor A {
    input i: int
    output o: int
    reaction(i) -> o {= lf_set(o, i->value * 10); =}
}
reactor M {
    input [2] mi: int
    output [2] mo: int
    reaction(mi) -> mo {= for (int k = 0; k < 2; k++) lf_set(mo[k], mi[k]->value + 1); =}
}
reactor Main {
    instance [2] x: A = A()
    instance m: M = M()
    state got: int = 0;
    reaction(startup) -> x.i, m.mi {=
        lf_set(x_0.i, 1); lf_set(x_1.i, 2); lf_set(m.mi[0], 5); lf_set(m.mi[1], 6);
    =}
    reaction(x.o) {= validate(x_0.o->value == 10 && x_1.o->value == 20); self->got++; =}
    reaction(m.mo) => x.o {=
        validate(m.mo[0]->value == 6 && m.mo[1]->value == 7);
        validate(lf_is_present(x_0.o) && x_1.o->value == 20);
        self->got++;
    =}
    reaction(shutdown) {= validate(self->got == 2); printf("CHILD PORTS PASSED\\n"); =}
}
deployment { instance main: Main = Main() }
"""

        def inspect(generated):
            header = (generated / "Main/Main.h").read_text()
            body = (generated / "Main/Main.c").read_text()
            for member in range(2):
                self.assertIn(f"LF_CHILD_INPUT_SOURCES(x_{member}, i, 1, 1, 1);", header)
                self.assertIn(f"LF_CHILD_OUTPUT_EFFECTS(x_{member}, o, 1, 1, 1);", header)
                self.assertIn(f"LF_CHILD_OUTPUT_OBSERVERS(x_{member}, o, 1, 1, 1);", header)
                self.assertIn(f"LF_PORT_REGISTER_SOURCE(self->x_{member}[0].i, self->reaction0, 1);", body)
            self.assertIn("LF_CHILD_INPUT_SOURCES(m, mi, 1, 2, 1);", header)
            self.assertIn("LF_CHILD_OUTPUT_EFFECTS(m, mo, 1, 2, 1);", header)
            self.assertIn("LF_DEFINE_REACTION_STRUCT(Reactor_Main, reaction0, 4);", header)
            self.assertIn("LF_MULTIPORT_PTR_INSTANCE(Reactor_M, mi, 2);", body)
            self.assertIn("LF_PORT_REGISTER_OBSERVER(self->x_1[0].o, self->reaction2, 1);", body)
            self.assertNotIn("LF_SCOPE_PORT(Reactor_Main, x_0.", body)

        self.assertEqual(self.compile_and_run(source, inspect).count("CHILD PORTS PASSED"), 1)

    def test_whole_bank_in_rflow(self):
        # The frontend always splits banks; RFlow can also keep one whole
        # (rflow.instance with a width). The backend then sizes the queues for
        # every member and gives the body the LF view y[i].
        source = """
reactor Y {
    input in: int
    state got: int = 0;
    reaction(in) {= self->got += in->value; =}
    reaction(shutdown) {= printf("MEMBER GOT %d\\n", self->got); =}
}
reactor Main {
    instance y: Y = Y()
    reaction(startup) -> y.in {= for (int i = 0; i < y_width; i++) lf_set(y[i].in, 10 * i + 1); =}
}
deployment { instance main: Main = Main() }
"""

        def widen(mlir):
            whole, count = re.subn(
                r'rflow\.instance @Y\(\) : \(\) -> !rflow\.instance loc\("y"\)',
                '"rflow.instance"() {reactor_type = @Y, width = 3 : i64} : () -> !rflow.instance',
                mlir)
            self.assertEqual(count, 1, mlir)
            return whole

        def inspect(generated):
            start = (generated / "lf_start.c").read_text()
            self.assertIn("LF_DEFINE_REACTION_QUEUE(Main_ReactionQueue, 7)", start)
            self.assertIn("struct _Reactor_Y_y y[3];", (generated / "Main/Main.c").read_text())

        output = self.compile_and_run(source, inspect, widen)
        self.assertEqual(sorted(re.findall(r"MEMBER GOT (\d+)", output)), ["1", "11", "21"])

if __name__ == "__main__":
    unittest.main()
