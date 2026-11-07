# ReactorUC C integration regression

Run after rebuilding the frontend and `rflow-translate`:

```sh
CC=/usr/bin/cc CXX=/usr/bin/c++ \
RFLOW_PARSER=/absolute/path/to/ulf-parser \
RFLOW_OPT=/absolute/path/to/rflow-opt \
RFLOW_TRANSLATE=/absolute/path/to/rflow-translate \
REACTOR_UC=/absolute/path/to/reactor-uc \
python3 test/Target/ReactorUC/test_bank_multiport.py -v
```

Keep the frontend's required `LD_LIBRARY_PATH` in the environment. CMake, Ninja,
a C compiler, and a local ReactorUC checkout are required. All generated files
and builds live in temporary directories. No generated C is patched.

Set `CC` and `CXX` to real C/C++ compilers on your machine. This avoids picking
up the frontend's linker wrapper from `PATH`: its `-fuse-ld=lld` option causes
unused-argument errors under ReactorUC's `-Werror` during C compilation.

The test runs ULF -> MLIR -> rflow-opt -> ReactorUC C -> CMake/Ninja -> executable.
It checks a two-member bank with two channels per port, with and without delay,
plus scalar ports on ordinary instances and two-member banks. Generated C checks verify member/channel mapping, array
widths, separate connection declarations and reaction dependency capacity.
Runtime assertions check presence, channel values, distinct sending members
and exactly one receive reaction per receiver before shutdown.

The local runtime has a malformed DEBUG format string in
`Connection_register_downstream`; this test builds with
`LF_LOG_LEVEL_CONN=LF_LOG_LEVEL_INFO` to avoid that unrelated undefined behavior.
The runtime is not modified. This script is opt-in, not part of the MLIR-only
lit suite.

This does not establish support for arbitrary fan-out or width-one multiport C
array syntax: the current IR defaults port width to one, so it does not retain
the distinction between a scalar and an explicitly declared width-one port.
