// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf
"rflow.reactor"() ({
    ^bb0(%receive: !rflow.input<index> loc("receive"), %send: !rflow.output<index> loc("send"), %finished: !rflow.output<i1> loc("finished"), %count: index loc("count")):
        %pingsLeft = rflow.state %count : index loc("pingsLeft")
        %serve     = rflow.action logical : !rflow.action loc("serve")
        %boot = rflow.startup : !rflow.trigger loc("boot")
        "rflow.reaction"() ({
            ^bb0(%boot_t: !rflow.trigger, %serve_t: !rflow.action, %pingsLeft_o: index, %send_s: !rflow.output<index>):
                %cur  = rflow.load %pingsLeft_o : index -> index
                %one  = arith.constant 1 : index
                %next = arith.subi %cur, %one : index
                rflow.store %pingsLeft_o, %next : index, index loc("pingsLeft")
                rflow.store %send_s, %cur : !rflow.output<index>, index
        }) {function_type = (!rflow.trigger, !rflow.action, index) -> (!rflow.output<index>), triggers = ["boot", "serve"], observes = ["pingsLeft"], sources = ["send"], sym_name = "do_send"} : () -> ()

        "rflow.reaction"() ({
            ^bb0(%receive_t: !rflow.input<index>, %pingsLeft_o: index, %count_o: index, %serve_s: !rflow.action, %finished_s: !rflow.output<i1>):
                %v    = rflow.load %receive_t : !rflow.input<index> -> index
                %zero = arith.constant 0 : index
                %gt   = arith.cmpi sgt, %pingsLeft_o, %zero : index
                scf.if %gt {
                    rflow.schedule %serve_s
                } else {
                    rflow.store %pingsLeft_o, %count_o : index, index
                }
                %true = arith.constant true
                %fin  = arith.xori %gt, %true : i1
                rflow.store %finished_s, %fin : !rflow.output<i1>, i1
        }) {function_type = (!rflow.input<index>, index, index) -> (!rflow.action, !rflow.output<i1>), triggers = ["receive"], observes = ["pingsLeft", "count"], sources = ["serve", "finished"], sym_name = "do_receive"} : () -> ()
}) {function_type = (!rflow.input<index>) -> (!rflow.output<index>, !rflow.output<i1>), input_names = ["receive"], output_names = ["send", "finished"], sym_name = "Ping"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%receive: !rflow.input<index> loc("receive"), %finished: !rflow.input<i1> loc("finished"), %send: !rflow.output<index> loc("send"),%expected: index loc("expected")):
        %zero = arith.constant 0 : index
        %count = rflow.state %zero : index loc("count")
        "rflow.reaction"() ({
            ^bb0(%receive_t: !rflow.input<index>, %count_o: index, %send_s: !rflow.output<index>):
                %v   = rflow.load %receive_t : !rflow.input<index> -> index
                %one = arith.constant 1 : index
                %new = arith.addi %count_o, %one : index
                rflow.store %count_o, %new : index, index
                rflow.store %send_s, %v : !rflow.output<index>, index
        }) {function_type = (!rflow.input<index>, index) -> (!rflow.output<index>), triggers = ["receive"], observes = ["count"], sources = ["send"], sym_name = "on_receive"} : () -> ()
        "rflow.reaction"() ({
            ^bb0(%finished_t: !rflow.input<i1>, %count_o: index):
                %zero_arg = arith.constant 0 : index
                rflow.store %count_o, %zero_arg : index, index
        }) {function_type = (!rflow.input<i1>, index) -> (), triggers = ["finished"], observes = ["count"], sources = [], sym_name = "on_finish"} : () -> ()
}) {function_type = (!rflow.input<index>, !rflow.input<i1>) -> (!rflow.output<index>), input_names = ["receive", "finished"], output_names = ["send"], sym_name = "Pong"} : () -> ()


"rflow.reactor"() ({
    ^bb0():
        %count     = rflow.parameter 1000000 : index loc("count")
        %expected  = rflow.parameter 1000000 : index loc("expected")
        %ping = rflow.instance @Ping (%count : index) loc("ping")
        %pong = rflow.instance @Pong (%expected : index) loc("pong")
        rflow.connect(%ping:output(0), %pong:input(0))
        rflow.connect(%pong:output(0), %ping:input(0))
        rflow.connect(%ping:output(1), %pong:input(1))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "PingPong"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %arg0 = rflow.instance @PingPong() loc("ping_pong")
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "my_deployment"} : () -> () loc("my_deployment")
