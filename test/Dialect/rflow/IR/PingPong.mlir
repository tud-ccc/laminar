// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf

rflow.reactor @Ping
    inputs(%receive: !rflow.input<i64>)
    outputs(%send: !rflow.output<i64>, %finished: !rflow.output<i1>)
{
    %count     = rflow.parameter @count : i64 = 1000000 : i64
    %pingsLeft = rflow.state @pingsLeft: i64 = %count
    %serve     = rflow.action @serve logical : !rflow.action
    %boot = rflow.startup : !rflow.trigger

    // reaction(start, serve) -> send
    %send_val = rflow.reaction @do_send(
        %boot: !rflow.trigger,
        %serve: !rflow.action,
        %pingsLeft: i64
    ) -> i64 {
        %cur  = rflow.load %pingsLeft : i64 -> i64
        %one  = arith.constant 1 : i64
        %next = arith.subi %cur, %one : i64
        rflow.store %next to %pingsLeft : i64 -> i64
        rflow.yield %cur : i64
    }
    rflow.output %send_val to %send : i64 -> !rflow.output<i64>

    // reaction(receive) -> serve, finished
    %fin_val = rflow.reaction @on_receive(
        %receive: !rflow.input<i64>,
        %pingsLeft: i64,
        %serve: !rflow.action,
        %count: i64
    ) -> i1 {
        %v    = rflow.input %receive : !rflow.input<i64> -> i64
        %zero = arith.constant 0 : i64
        %gt   = arith.cmpi sgt, %pingsLeft, %zero : i64
        scf.if %gt {
            rflow.schedule %serve
        } else {
            rflow.store %count to %pingsLeft : i64 -> i64
        }
        %true     = arith.constant true
        %fin = arith.xori %gt, %true : i1
        rflow.yield %fin : i1
    }
    rflow.output %fin_val to %finished : i1 -> !rflow.output<i1>
}

rflow.reactor @Pong
    inputs(%receive: !rflow.input<i64>, %finish: !rflow.input<i1>)
    outputs(%send: !rflow.output<i64>)
{
    %expected = rflow.parameter @expected : i64 = 1000000 : i64

    %count = rflow.state @count: i64 = 0

    // reaction(receive) -> send
    %send_val = rflow.reaction @on_receive(
        %receive: !rflow.input<i64>,
        %count: i64
    ) -> i64 {
        %v   = rflow.input %receive : !rflow.input<i64> -> i64
        %one = arith.constant 1 : i64
        %new = arith.addi %count, %one : i64
        rflow.store %new to %count : i64 -> i64
        rflow.yield %v : i64
    }
    rflow.output %send_val to %send : i64 -> !rflow.output<i64>

    // reaction(finish)
    rflow.reaction @on_finish(
        %finish: !rflow.input<i1>,
        %count: i64
    ) {
        %zero = arith.constant 0 : i64
        rflow.store %zero to %count : i64 -> i64
        rflow.print "Success.\00"
        rflow.yield
    }
}

rflow.deployment @name {
    rflow.instance @Ping as @ping
    rflow.instance @Pong as @pong
    rflow.connect @ping output(0) -> @pong input(0) : i64
    rflow.connect @pong output(0) -> @ping input(0) : i64
    rflow.connect @ping output(1) -> @pong input(1)  : i1
}
