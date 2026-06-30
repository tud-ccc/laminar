// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf
"rflow.reactor"() ({
    ^bb0(%arg0: !rflow.input<index> loc("receive"), %arg1: !rflow.output<index> loc("send"), %arg2: !rflow.output<i1> loc("finished")):
        %count     = rflow.parameter 100 : index loc("count")
        %pingsLeft = rflow.state %count : index loc("pingsLeft")
        %serve     = rflow.action logical : !rflow.action loc("serve")
        %boot = rflow.startup : !rflow.trigger loc("boot")
        "rflow.reaction"() ({
            ^bb0(%boot: !rflow.trigger, %serve: !rflow.action, %arg1: !rflow.output<index>):
                %cur  = rflow.load %pingsLeft : index -> index 
                %one  = arith.constant 1 : index
                %next = arith.subi %cur, %one : index
                rflow.store %pingsLeft, %next : index, index loc("pingsLeft")
                rflow.store %arg1, %cur : !rflow.output<index>, index
        }) {function_type = (!rflow.trigger, !rflow.action) -> (!rflow.output<index>), triggers = ["boot"], observes = [],sources = ["arg1"], sym_name = "do_send"} : () -> ()

        "rflow.reaction"() ({
            ^bb0(%arg0: !rflow.input<index>, %serve: !rflow.action, %arg2: !rflow.output<i1>):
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
        }) {function_type = (!rflow.input<index>) -> (!rflow.action, !rflow.output<index>), triggers = ["arg0"], observes = [],sources = ["serve", "arg2"], sym_name = "do_receive"} : () -> ()
}) {function_type = (!rflow.input<index>) -> (!rflow.output<index>, !rflow.output<i1>), input_names = ["receive"], output_names = ["send", "finished"], sym_name = "Ping"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%receive: !rflow.input<index>, %finish: !rflow.input<i1>,%send: !rflow.output<index>):
        %expected = rflow.parameter 1000000: index loc("expected")
        %count = rflow.state 0 : index loc("count")
        "rflow.reaction"() ({
            ^bb0(%receive: !rflow.input<index>,%send: !rflow.output<index>):
                %v   = rflow.load %receive : !rflow.input<index> -> index
                %one = arith.constant 1 : index
                %new = arith.addi %count, %one : index
                rflow.store %count, %new : index, index
                rflow.store %send, %v : !rflow.output<index>, index
        }) {function_type = (!rflow.input<index>) -> (!rflow.output<index>), triggers = ["receive"], observes = [],sources = ["send"], sym_name = "on_receive"} : () -> ()
        rflow.reaction @on_finish
            ^bb0(%finish: !rflow.input<i1>):
                %zero = arith.constant 0 : index
                rflow.store %count, %zero : index, index
        }) {function_type = (!rflow.input<i1>) -> (), triggers = ["finish"], observes = [],sources = [""], sym_name = "on_finish"} : () -> ()
}) {function_type = (!rflow.input<index>, !rflow.input<i1>) -> (!rflow.output<index>), input_names = ["receive", "finish" ], output_names = ["send"], sym_name = "Pong"} : () -> ()

"rflow.reactor"() ({
    ^bb0():
        rflow.instance @Ping as @ping (count = 1000000 : index)
        rflow.instance @Pong as @pong (expected = 1000000 : index)
        rflow.connect @ping output(0) -> @pong input(0) : index
        rflow.connect @pong output(0) -> @ping input(0) : index
        rflow.connect @ping output(1) -> @pong input(1)  : i1
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "PingPong"} : () -> ()
"rflow.deployment"() ({
    ^bb0():
        rflow.instance @PingPong as @ping_pong
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "my_deployment"} : () -> ()
