// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf
"rflow.reactor"() ({
    ^bb0(%arg0: !rflow.input<index> loc("receive"), %arg1: !rflow.output<index> loc("send"), %arg2: !rflow.output<i1> loc("finished")):
        %count     = rflow.parameter @count : index
        %pingsLeft = rflow.state @pingsLeft: index = %count
        %serve     = rflow.action @serve logical : !rflow.action
        %boot = rflow.startup : !rflow.trigger
        rflow.reaction @do_send
            triggers(%boot: !rflow.trigger, %serve: !rflow.action)
            observes()
            sources(%arg1: !rflow.output<index>)
        {
            %cur  = rflow.load %pingsLeft : index -> index
            %one  = arith.constant 1 : index
            %next = arith.subi %cur, %one : index
            rflow.store %pingsLeft, %next : index, index
            rflow.store %arg1, %cur : !rflow.output<index>, index
        }
        rflow.reaction @on_receive
            triggers(%arg0: !rflow.input<index>)
            observes()
            sources(%serve: !rflow.action, %arg2: !rflow.output<i1>)
        {
            %v    = rflow.load %arg0 : !rflow.input<index> -> index
            %zero = arith.constant 0 : index
            %gt   = arith.cmpi sgt, %pingsLeft, %zero : index
            scf.if %gt {
                rflow.schedule %serve
            } else {
                rflow.store %pingsLeft, %count : index, index
            }
            %true = arith.constant true
            %fin  = arith.xori %gt, %true : i1
            rflow.store %arg2, %fin : !rflow.output<i1>, i1
        }
}) {function_type = (!rflow.input<index>) -> (!rflow.output<index>, !rflow.output<i1>), input_names = ["receive"], output_names = ["send", "finished"], sym_name = "Ping"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%receive: !rflow.input<index>, %finish: !rflow.input<i1>,%send: !rflow.output<index>):
        %expected = rflow.parameter @expected : index
        %count = rflow.state @count: index = 0
        rflow.reaction @on_receive
            triggers(%receive: !rflow.input<index>)
            observes()
            sources(%send: !rflow.output<index>)
        {
            %v   = rflow.load %receive : !rflow.input<index> -> index
            %one = arith.constant 1 : index
            %new = arith.addi %count, %one : index
            rflow.store %count, %new : index, index
            rflow.store %send, %v : !rflow.output<index>, index
        }
        rflow.reaction @on_finish
            triggers(%finish: !rflow.input<i1>)
            observes()
            sources()
        {
            %zero = arith.constant 0 : index
            rflow.store %count, %zero : index, index
        }
}) {function_type = (!rflow.input<index>, !rflow.input<i1>) -> (!rflow.output<index>), input_names = ["receive", "finish" ], output_names = ["send"], sym_name = "Pong"} : () -> ()

"rflow.reactor"() ({
    rflow.instance @Ping as @ping (count = 1000000 : index)
    rflow.instance @Pong as @pong (expected = 1000000 : index)
    rflow.connect @ping output(0) -> @pong input(0) : index
    rflow.connect @pong output(0) -> @ping input(0) : index
    rflow.connect @ping output(1) -> @pong input(1)  : i1
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "PingPong"} : () -> ()
rflow.deployment @my_deployment {
    rflow.instance @PingPong as @ping_pong
}
