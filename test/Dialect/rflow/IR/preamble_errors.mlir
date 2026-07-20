// RUN: rflow-opt --split-input-file --verify-diagnostics %s

// expected-error @below {{expected valid '@'-identifier for symbol name}}
rflow.preamble emit = source "static int missing_name;\0A"

// -----

"rflow.reactor"() ({
  ^bb0():
    // expected-error @below {{must be at module scope}}
    rflow.preamble @Local emit = source "static int local;\0A"
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadLocalDefinition"} : () -> ()

// -----

"rflow.reactor"() ({
  ^bb0():
    // expected-error @below {{references unknown preamble 'Missing'}}
    rflow.preamble_include @Missing
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "MissingInclude"} : () -> ()

// -----

"rflow.reactor"() ({
  ^bb0():
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "NotAPreamble"} : () -> ()

"rflow.reactor"() ({
  ^bb0(%in: !rflow.input<i32> loc("in")):
    // expected-error @below {{reference 'NotAPreamble' is not a preamble}}
    rflow.preamble_include @NotAPreamble
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadInclude"} : () -> ()
