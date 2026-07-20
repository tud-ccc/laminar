// RUN: rflow-opt %s
//
// PingPong benchmark modeled in rflow IR.
// Based on https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf
module {
  "rflow.reactor"() ({
  ^bb0(%arg0: i64 loc("count"), %arg1: !rflow.input<i64> loc("receive"), %arg2: !rflow.input<i1> loc("start"), %arg3: !rflow.output<i64> loc("send"), %arg4: !rflow.output<i1> loc("finished")):
    %0 = "rflow.state"(%arg0) : (i64) -> i64 loc(#loc6)
    %1 = "rflow.action"() {is_logical} : () -> !rflow.action loc(#loc7)
    "rflow.reaction"(%arg2, %1, %arg3) {effects = ["send"], observers = [], operand_segment_sizes = array<i32: 2, 0, 1>, sourceblock = dense_resource<sourceelement_40> : tensor<40xui8>, sources = ["start", "serve"]} : (!rflow.input<i1>, !rflow.action, !rflow.output<i64>) -> () loc(#loc)
    "rflow.reaction"(%arg1, %1, %arg4) {effects = ["serve", "finished"], observers = [], operand_segment_sizes = array<i32: 1, 0, 2>, sourceblock = dense_resource<sourceelement_201> : tensor<201xui8>, sources = ["receive"]} : (!rflow.input<i64>, !rflow.action, !rflow.output<i1>) -> () loc(#loc)
  }) {function_type = (!rflow.input<i64>, !rflow.input<i1>) -> (!rflow.output<i64>, !rflow.output<i1>), input_names = ["receive", "start"], output_names = ["send", "finished"], parameter_names = ["count"], parametertypes = [i64], sym_name = "Ping"} : () -> () loc(#loc)
  "rflow.reactor"() ({
  ^bb0(%arg0: i64 loc("expected"), %arg1: !rflow.input<i64> loc("receive"), %arg2: !rflow.input<i1> loc("finish"), %arg3: !rflow.output<i64> loc("send")):
    %c0_i64 = arith.constant 0 : i64 loc(#loc)
    %0 = "rflow.state"(%c0_i64) : (i64) -> i64 loc(#loc1)
    "rflow.reaction"(%arg1, %arg3) {effects = ["send"], observers = [], operand_segment_sizes = array<i32: 1, 0, 1>, sourceblock = dense_resource<sourceelement_105> : tensor<105xui8>, sources = ["receive"]} : (!rflow.input<i64>, !rflow.output<i64>) -> () loc(#loc)
    "rflow.reaction"(%arg2) {effects = [], observers = [], operand_segment_sizes = array<i32: 1, 0, 0>, sourceblock = dense_resource<sourceelement_95> : tensor<95xui8>, sources = ["finish"]} : (!rflow.input<i1>) -> () loc(#loc)
  }) {function_type = (!rflow.input<i64>, !rflow.input<i1>) -> !rflow.output<i64>, input_names = ["receive", "finish"], output_names = ["send"], parameter_names = ["expected"], parametertypes = [i64], sym_name = "Pong"} : () -> () loc(#loc)
} loc(#loc)

"rflow.reactor"() ({
    ^bb0():
        %count     = rflow.parameter 1000000 : index loc("count")
        %expected  = rflow.parameter 1000000 : index loc("expected")
        %ping = rflow.instance @Ping(%count) : (index) -> !rflow.instance loc("ping")
        %pong = rflow.instance @Pong(%expected) : (index) -> !rflow.instance loc("pong")
        rflow.connect(%ping:output(0), %pong:input(0))
        rflow.connect(%pong:output(0), %ping:input(0))
        rflow.connect(%ping:output(1), %pong:input(1))
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "PingPong"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %arg0 = rflow.instance @PingPong() : () -> !rflow.instance loc("ping_pong")
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "my_deployment"} : () -> () loc("my_deployment")
#loc1 = loc("count")
#loc2 = loc("receive")
#loc3 = loc("start")
#loc4 = loc("send")
#loc5 = loc("finished")
#loc8 = loc("expected")
#loc9 = loc("finish")
#loc = loc(unknown)
#loc6 = loc("pingsLeft")
#loc7 = loc("serve")
{-#
  dialect_resources: {
    builtin: {
      sourceelement_40: "0x010000000A202020206C665F7365742873656E642C2073656C662D3E70696E67734C6566742D2D293B0A2020",
      sourceelement_201: "0x010000000A202020206966202873656C662D3E70696E67734C656674203E203029207B0A20202020202020206C665F7363686564756C652873657276652C2030293B0A202020207D20656C7365207B0A20202020202020202F2F2072657365742070696E67734C65667420666F72206E65787420697465726174696F6E0A202020202020202073656C662D3E70696E67734C656674203D2073656C662D3E636F756E743B0A20202020202020206C665F7365742866696E69736865642C2074727565293B0A202020207D0A2020",
      sourceelement_105: "0x010000000A2020202073656C662D3E636F756E742B2B3B0A202020202F2F207072696E74662822526563656976656420257A755C6E222C20726563656976652D3E76616C7565293B0A202020206C665F7365742873656E642C20726563656976652D3E76616C7565293B0A2020",
      sourceelement_95: "0x010000000A2020202076616C69646174652873656C662D3E636F756E74203D3D2073656C662D3E6578706563746564293B0A202020207072696E74662822537563636573732E5C6E22293B0A2020202073656C662D3E636F756E74203D20303B0A2020"
    }
  }
#-}
