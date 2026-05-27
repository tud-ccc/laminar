// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf

rflow.reactor @Ping
    inputs(%receive: !rflow.input<index>)
    outputs(%send: !rflow.output<index>, %finished: !rflow.output<i1>)
{
    %count     = rflow.parameter @count : index = 1000000 : index
    %pingsLeft = rflow.state @pingsLeft: index = %count
    %serve     = rflow.action @serve logical : !rflow.action
    %boot = rflow.startup : !rflow.trigger

    // reaction(start, serve) -> send
    %send_val = rflow.reaction @do_send(
        %boot: !rflow.trigger,
        %serve: !rflow.action,
        %pingsLeft: index
    ) -> index {
        %cur  = rflow.load %pingsLeft : index -> index
        %one  = arith.constant 1 : index
        %next = arith.subi %cur, %one : index
        rflow.store %next to %pingsLeft : index -> index
        rflow.yield %cur : index
    }
    rflow.output %send_val to %send : index -> !rflow.output<index>

    // reaction(receive) -> serve, finished
    %fin_val = rflow.reaction @on_receive(
        %receive: !rflow.input<index>,
        %pingsLeft: index,
        %serve: !rflow.action,
        %count: index
    ) -> i1 {
        %v    = rflow.input %receive : !rflow.input<index> -> index
        %zero = arith.constant 0 : index
        %gt   = arith.cmpi sgt, %pingsLeft, %zero : index
        scf.if %gt {
            rflow.schedule %serve
        } else {
            rflow.store %count to %pingsLeft : index -> index
        }
        %true     = arith.constant true
        %fin = arith.xori %gt, %true : i1
        rflow.yield %fin : i1
    }
    rflow.output %fin_val to %finished : i1 -> !rflow.output<i1>
}

rflow.reactor @Pong
    inputs(%receive: !rflow.input<index>, %finish: !rflow.input<i1>)
    outputs(%send: !rflow.output<index>)
{
    %expected = rflow.parameter @expected : index = 1000000 : index

    %count = rflow.state @count: index = 0

    // reaction(receive) -> send
    %send_val = rflow.reaction @on_receive(
        %receive: !rflow.input<index>,
        %count: index
    ) -> index {
        %v   = rflow.input %receive : !rflow.input<index> -> index
        %one = arith.constant 1 : index
        %new = arith.addi %count, %one : index
        rflow.store %new to %count : index -> index
        rflow.yield %v : index
    }
    rflow.output %send_val to %send : index -> !rflow.output<index>

    // reaction(finish)
    rflow.reaction @on_finish(
        %finish: !rflow.input<i1>,
        %count: index
    ) {
        %zero = arith.constant 0 : index
        rflow.store %zero to %count : index -> index
        rflow.print "Success.\00"
        rflow.yield
    }
}

rflow.reactor @PingPong
  inputs()
  outputs()
{
    rflow.instance @Ping as @ping
    rflow.instance @Pong as @pong
    rflow.connect @ping output(0) -> @pong input(0) : index
    rflow.connect @pong output(0) -> @ping input(0) : index
    rflow.connect @ping output(1) -> @pong input(1)  : i1

}

rflow.deployment @my_deployment {
    rflow.instance @PingPong as @ping_pong
}
