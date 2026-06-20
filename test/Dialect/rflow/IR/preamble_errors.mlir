// RUN: rflow-opt --split-input-file --verify-diagnostics %s

// expected-error @below {{at module scope requires a symbol name}}
rflow.preamble emit = source "static int missing_name;\0A"

// -----

rflow.reactor @BadLocalDefinition {
  // expected-error @below {{inside a reactor must not specify a symbol name}}
  rflow.preamble @Local emit = source "static int local;\0A"
}

// -----

rflow.reactor @MissingInclude {
  // expected-error @below {{references unknown preamble '@Missing'}}
  rflow.preamble_include @Missing
}

// -----

rflow.reactor @NotAPreamble {
}

rflow.reactor @BadInclude inputs(%in: !rflow.input<i32>) {
  // expected-error @below {{reference '@NotAPreamble' is not a preamble}}
  rflow.preamble_include @NotAPreamble
}
