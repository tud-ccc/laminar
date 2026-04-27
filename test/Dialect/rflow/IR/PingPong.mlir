// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf

rflow.reactor @Ping
    inputs(%receive: !rflow.input<i64>, %start: !rflow.input<i1>)
    outputs(%send: !rflow.output<i64>, %finished: !rflow.output<i1>)
{
    rflow.parameter @count : i64 = 1000000 : i64

    %pingsLeft = rflow.state : i64 = 1000000
    %serve     = rflow.action logical : !rflow.action

    // reaction(start, serve) -> send
    %send_val = rflow.reaction @do_send(
        %start_port: !rflow.input<i1>,
        %serve_arg:  !rflow.action,
        %pl:         i64
    ) -> i64 {
        %cur  = rflow.load %pl : i64 -> i64
        %one  = arith.constant 1 : i64
        %next = arith.subi %cur, %one : i64
        rflow.store %next to %pl : i64 -> i64
        rflow.yield %cur : i64
    }
    rflow.output %send_val to %send : i64 -> !rflow.output<i64>

    // reaction(receive) -> serve, finished
    %fin_val = rflow.reaction @on_receive(
        %receive_port: !rflow.input<i64>,
        %pl2:          i64,
        %srv:          !rflow.action
    ) -> i1 {
        %v    = rflow.input %receive_port : !rflow.input<i64> -> i64
        %zero = arith.constant 0 : i64
        %gt   = arith.cmpi sgt, %v, %zero : i64
        scf.if %gt {
            rflow.schedule %srv
        } else {
            // reset pingsLeft
            %count = arith.constant 1000000 : i64
            rflow.store %count to %pl2 : i64 -> i64
        }
        rflow.yield %gt : i1
    }
    rflow.output %fin_val to %finished : i1 -> !rflow.output<i1>
}

rflow.reactor @Pong
    inputs(%receive: !rflow.input<i64>, %finish: !rflow.input<i1>)
    outputs(%send: !rflow.output<i64>)
{
    rflow.parameter @expected : i64 = 1000000 : i64

    %count = rflow.state : i64 = 0

    // reaction(receive) -> send
    %send_val = rflow.reaction @on_receive(
        %receive_port: !rflow.input<i64>,
        %cnt:          i64
    ) -> i64 {
        %v   = rflow.input %receive_port : !rflow.input<i64> -> i64
        %one = arith.constant 1 : i64
        %new = arith.addi %cnt, %one : i64
        rflow.store %new to %cnt : i64 -> i64
        rflow.yield %v : i64
    }
    rflow.output %send_val to %send : i64 -> !rflow.output<i64>

    // reaction(finish)
    rflow.reaction @on_finish(%finish_port: !rflow.input<i1>, %cnt2: i64) {
        %zero = arith.constant 0 : i64
        rflow.store %zero to %cnt2 : i64 -> i64
        rflow.print "Success.\00"
        rflow.yield
    }
}

rflow.reactor @Main() main {
    rflow.instance @Ping as @ping
    rflow.instance @Pong as @pong
    rflow.connect @ping output("send")     -> @pong input("receive") : i64
    rflow.connect @pong output("send")     -> @ping input("receive") : i64
    rflow.connect @ping output("finished") -> @pong input("finish")  : i1
}