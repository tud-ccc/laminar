// RUN: rflow-opt %s

#loc1 = loc("count")
#loc2 = loc("receive")
#loc3 = loc("send")
#loc4 = loc("finished")
#loc10 = loc("expected")
#loc11 = loc("finish")
module {
  "rflow.preamble"() {sourceblock = dense_resource<sourceelement_18> : tensor<18xui8>, sym_name = "preamble0"} : () -> () loc(#loc)
  "rflow.reactor"() ({
  ^bb0(%arg0: i64 loc("count"), %arg1: !rflow.input<i64[1]> loc("receive"), %arg2: !rflow.output<i64[1]> loc("send"), %arg3: !rflow.output<i1[1]> loc("finished")):
    %0 = "rflow.state"(%arg0) : (i64) -> i64 loc(#loc5)
    %1 = "rflow.action"() {is_logical} : () -> !rflow.action loc(#loc6)
    %2 = "rflow.startup"() : () -> !rflow.startup loc(#loc7)
    "rflow.reaction"(%2, %1, %arg2) {effects = ["send"], observers = [], operand_segment_sizes = array<i32: 2, 0, 1>, sourceblock = dense_resource<do_send> : tensor<32xui8>, sources = ["startup", "serve"], sym_name = "do_send"} : (!rflow.startup, !rflow.action, !rflow.output<i64[1]>) -> () loc(#loc8)
    "rflow.reaction"(%arg1, %1, %arg3) {effects = ["serve", "finished"], observers = [], operand_segment_sizes = array<i32: 1, 0, 2>, sourceblock = dense_resource<on_receive> : tensor<193xui8>, sources = ["receive"], sym_name = "on_receive"} : (!rflow.input<i64[1]>, !rflow.action, !rflow.output<i1[1]>) -> () loc(#loc9)
  }) {function_type = (!rflow.input<i64[1]>) -> (!rflow.output<i64[1]>, !rflow.output<i1[1]>), input_names = ["receive"], output_names = ["send", "finished"], parameter_names = ["count"], parametertypes = [i64], sym_name = "Ping"} : () -> () loc(#loc)


  "rflow.reactor"() ({
  ^bb0(%arg0: i64 loc("expected"), %arg1: !rflow.input<i64[1]> loc("receive"), %arg2: !rflow.input<i1[1]> loc("finish"), %arg3: !rflow.output<i64[1]> loc("send")):
    %c0_i64 = arith.constant 0 : i64 loc(#loc)
    %0 = "rflow.state"(%c0_i64) : (i64) -> i64 loc(#loc1)
    "rflow.reaction"(%arg1, %arg3) {effects = ["send"], observers = [], operand_segment_sizes = array<i32: 1, 0, 1>, sourceblock = dense_resource<on_receive_1> : tensor<97xui8>, sources = ["receive"], sym_name = "on_receive"} : (!rflow.input<i64[1]>, !rflow.output<i64[1]>) -> () loc(#loc9)
    "rflow.reaction"(%arg2) {effects = [], observers = [], operand_segment_sizes = array<i32: 1, 0, 0>, sourceblock = dense_resource<on_finish> : tensor<87xui8>, sources = ["finish"], sym_name = "on_finish"} : (!rflow.input<i1[1]>) -> () loc(#loc12)
  }) {function_type = (!rflow.input<i64[1]>, !rflow.input<i1[1]>) -> !rflow.output<i64[1]>, input_names = ["receive", "finish"], output_names = ["send"], parameter_names = ["expected"], parametertypes = [i64], sym_name = "Pong"} : () -> () loc(#loc)
  "rflow.reactor"() ({
    %c1000000_i64 = arith.constant 1000000 : i64 loc(#loc1)
    %0 = "rflow.instance"(%c1000000_i64) {reactor_type = @Ping} : (i64) -> !rflow.instance loc(#loc13)
    %c1000000_i64_0 = arith.constant 1000000 : i64 loc(#loc10)
    %1 = "rflow.instance"(%c1000000_i64_0) {reactor_type = @Pong} : (i64) -> !rflow.instance loc(#loc14)
    "rflow.connect"(%0, %1) {dest_port = 1 : i64, source_port = 1 : i64, unique_id = 0 : i64} : (!rflow.instance, !rflow.instance) -> () loc(#loc)
    "rflow.connect"(%0, %1) {dest_port = 0 : i64, source_port = 0 : i64, unique_id = 1 : i64} : (!rflow.instance, !rflow.instance) -> () loc(#loc)
    "rflow.connect"(%1, %0) {dest_port = 0 : i64, source_port = 0 : i64, unique_id = 2 : i64} : (!rflow.instance, !rflow.instance) -> () loc(#loc)
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "PingPong"} : () -> () loc(#loc)
  "rflow.deployment"() ({
    %0 = "rflow.instance"() {reactor_type = @PingPong} : () -> !rflow.instance loc(#loc15)
  }) {sym_name = "DeployPingPong"} : () -> () loc(#loc)
} loc(#loc)
#loc = loc(unknown)
#loc5 = loc("pingsLeft")
#loc6 = loc("serve")
#loc7 = loc("startup")
#loc8 = loc("do_send")
#loc9 = loc("on_receive")
#loc12 = loc("on_finish")
#loc13 = loc("ping")
#loc14 = loc("pong")
#loc15 = loc("pingpong")

{-#
  dialect_resources: {
    builtin: {
      sourceelement_18: "0x010000002F2F2053616D706C6520507265616D626C65",
      do_send: "0x010000006C665F7365742873656E642C2073656C662D3E70696E67734C6566742D2D293B",
      on_receive: "0x010000006966202873656C662D3E70696E67734C656674203E203029207B0A20202020202020206C665F7363686564756C652873657276652C2030293B0A202020207D20656C7365207B0A20202020202020202F2F2072657365742070696E67734C65667420666F72206E65787420697465726174696F6E0A202020202020202073656C662D3E70696E67734C656674203D2073656C662D3E636F756E743B0A20202020202020206C665F7365742866696E69736865642C2074727565293B0A202020207D",
      on_receive_1: "0x0100000073656C662D3E636F756E742B2B3B0A202020202F2F207072696E74662822526563656976656420257A755C6E222C20726563656976652D3E76616C7565293B0A202020206C665F7365742873656E642C20726563656976652D3E76616C7565293B",
      on_finish: "0x0100000076616C69646174652873656C662D3E636F756E74203D3D2073656C662D3E6578706563746564293B0A202020207072696E74662822537563636573732E5C6E22293B0A2020202073656C662D3E636F756E74203D20303B"
    }
  }
#-}
