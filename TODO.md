# TODO List


Please rework the container related instructions: It currently crashes because it runs out of memory because of the qsrir.load op that in lowered to include an alloca.

qsrir.container: Provide memory space for the nested type, and a flag if the that tells if the value is present or not.

// llvm.mlir.global private @c0_data() {addr_space = 0 : i32} : !llvm.array<1 x i32>
// llvm.mlir.global private @c0_flag(dense<false> : tensor<1xi1>) {addr_space = 0 : i32} : !llvm.array<1 x i1>

qsrir.load: Loads the value from the container space and makes it available locally. Should be lowered to get a pointer to the memory space, do not copy it . Basically just reference the memory allocation. The reaction requires a pointer, so if the value is inside the contaier (the flag is true), that it should just pass the pointer of the container into the reaction.

//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   %flag     = memref.load %flag_ptr[%c0]
//   %v        = scf.if %flag -> !llvm.ptr {
//     %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//     scf.yield %data_ptr : !llvm.ptr
//   } else {
//     %null = llvm.mlir.zero : !llvm.ptr
//     scf.yield %null : !llvm.ptr
//   }

qsrir.store should write a local value into the memory space of the container. If the reaction did not produce a value aka the pointer is NULL, it should set the flag to false, if a value is present the flag should be true and a value be stored.

//   %as_int   = llvm.ptrtoint %ptr : !llvm.ptr to i64
//   %zero64   = arith.constant 0 : i64
//   %is_null  = arith.cmpi eq, %as_int, %zero64 : i64
//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   scf.if %is_null {
//     memref.store %false, %flag_ptr[%c0]
//   } else {
//     %val      = llvm.load %ptr : !llvm.ptr -> T
//     %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//     memref.store %val, %data_ptr[%c0]
//     memref.store %true, %flag_ptr[%c0]
//   }



## 25.06 UPDATE
- remove inline preamble

## 19.06 UPDATE
- Update `rflow.preamble` to a named definition plus include model.

  ```mlir
  rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A"
  rflow.preamble @ReactorPreamble emit = source "static int test = 42;\0A"

  rflow.reactor @Ping {
      rflow.preamble_include @FilePreamble
      rflow.preamble_include @ReactorPreamble
  }

  rflow.reactor @Pong inputs(%in: !rflow.input<i32>) {
      rflow.preamble_include @FilePreamble
  }
  ```

  Current rules:

  - `rflow.preamble @Name ...` is a module-level named definition
  - `rflow.preamble_include @Name` is used inside a reactor to reference it
  - the same preamble can be included by multiple reactors

## 18.06 UPDATE
- Align reaction source/effect/observe terminology

  Update the reaction terminology to match the intended model:

  - sources are the values that trigger a reaction
  - observes are values that can be read without triggering the reaction
  - effects are values produced or triggered by the reaction

## 16.06 UPDATE
- Add optional origin attribute to rflow.preamble

## 15.06 UPDATE
- Introduce an inline rflow.preamble operation for target-specific preamble code.
  
  `PreambleEmit` enum attribute to select whether the code should be emitted
  to the generated header or source file.

  This prototype supports `module-level` preambles for file/global code and
  `reactor-level` preambles nested inside rflow.reactor. 

It seems like
```mlir
rflow.preamble emit = source "static int test2 = 32;\0A"

rflow.reactor @WithPreamble {
    rflow.preamble emit = header "static int test = 42;\0A"
}

```

## 07.06 UPDATE
Merge InputOp into LoadOp

## 06.06 UPDATE
remove unused ops (AssertOp/LogOp/PresentOp/CastOp)

## 05.06 UPDATE
removed Symbol trait from ActionOp, StateOp and ParameterOp

## 02.06 UPDATE
implement part of ReactorUC codegen TODOs
- startup：effect_size_ via countStartupEffects 
- input：observers_size_ via countInputObservers 
- input：num_conns_out_ via countInputConnectionsOut 
- connect： number_of_downstreams_ via countInstanceOutputConnections

Remove default_value from ParameterOp and add parameter values to InstanceOp
Now it seems like
  ```mlir
    rflow.instance @Ping as @ping (count = 1000000 : index)
    rflow.instance @Pong as @pong (expected = 1000000 : index)

    rflow.instance @Sensor  as @sensor (threshold = 100 : i32){platform = "PICO", logging = "INFO"}
    rflow.instance @Monitor as @monitor {platform = "RIOT", joining_policy = "TIMER_ALIGNED"}
  ```

## 01.06 UPDATE
- collect ports from the block arguments and remove the OutputOp.
- to_c_type maps index to size_t

## 31.05 UPDATE
split rflow-analysis functions into element files:
- action{hpp/cpp}: countActionEffects/Sources/Observers
- input{hpp/cpp}: countInputEffects
- output{hpp/cpp}: countOutputSources
- reaction{hpp/cpp}: countTriggers/Sources/Effects
- connect{hpp/cpp}: countDownstreams/Upstreams/InstanceOutputConnections/InstanceInputSources
- reactor{hpp/cpp}: countInstances

remove the rflow.yield and update the rflow.store e.g.(write %cur into output port %send)
  ```mlir
    rflow.store %send, %cur : !rflow.output<index>, index
  ```
## 30.05 UPDATE
Add triggers/observes/sources into reactionop
- triggers: values that cause the reaction to execute (startup, input
  ports, actions used as triggers)
- observes: values the reaction reads but is NOT triggered by (the LF
  'uses' clause; these are the observers of a port/action)
- sources: values the reaction writes or schedules (output ports,
  scheduled actions)

  it seems like
  ```mlir
  %send_val = rflow.reaction @do_send
        triggers(%boot: !rflow.startup, %serve: !rflow.action)
        observes()
        sources()
        -> index {
       ... 
    }
  ```
## 26.05 UPDATE
- Map MLIR index type to size_t, update PingPong.mlir to use index type
- Compute numEvents/numReactions from deployment instances instead of heuristics
- Add countActionSources to RFlowCodeGen for ACTION_STRUCT/CTOR SourceSize
- Replace hardcoded MaxPendingEvents=1 with action.getMaxPendingEvents()
- Compute STARTUP_STRUCT effect count from reactions triggered by startup
- Use action.getMinDelay/MinSpacing attributes in LF_INITIALIZE_ACTION
- Use countInputEffects/countOutputSources for INPUT_CTOR/OUTPUT_CTOR
- Generated PingPong compiles and runs correctly with reactor-uc runtime"

## 21.05 Tasks

- Check [Reactor-UC's generator](https://github.com/lf-lang/reactor-uc/blob/main/lfc/core/src/main/kotlin/org/lflang/generator/uc/UcPortGenerator.kt) and see how to use **Interface** for code generator.
- Check [Reactor-UC's tutorial](https://github.com/lf-lang/reactor-uc-tutorial) to see if there is anything to test with the current code generator.
- Fix current code generator
  - int64_t and size_t, try use `index` type in MLIR
  - Hardcoded generation to be optimized

## 20.05 UPDATE
Successfully generated reactor-uc C code from rflow IR that compiles and runs with the reactor-uc runtime.

**Key fixes in code generation:**

- Fixed `LF_CHILD_INPUT_SOURCES` to always output 0 (this value represents reactions in the parent scope that directly source the port, not connection counts)
- Fixed `LF_ACTION_REGISTER_SOURCE` vs `LF_ACTION_REGISTER_EFFECT` distinction: if a reaction schedules an action via `rflow.schedule`, it uses `REGISTER_SOURCE`; if the action triggers the reaction, it uses `REGISTER_EFFECT`
- Fixed `LF_PORT_REGISTER_SOURCE` ordering: must be inside the `LF_INITIALIZE_REACTION` block, not after all reactions
- Added `StartupOp` support: generates `LF_DEFINE_STARTUP_STRUCT`, `LF_STARTUP_INSTANCE`, `LF_INITIALIZE_STARTUP`, `LF_STARTUP_REGISTER_EFFECT`
- Fixed `countActionEffects` for correct `EffectSize` in `LF_DEFINE_ACTION_STRUCT_VOID` and `LF_DEFINE_ACTION_CTOR_VOID`

**Generated files from PingPong.mlir:**
- `Ping.h/c`, `Pong.h/c`: reactor struct definitions and constructors
- `name.h/c`: deployment (main reactor) with child instances and connections
- `lf_start.c`: entry point with scheduler initialization

**Result:** Generated PingPong program compiles and runs. Level calculation succeeds (Ping.reaction0=0, Pong.reaction0=1, Ping.reaction1=2, Pong.reaction1=3). Startup trigger fires correctly. Program terminates due to `keep_alive=false` (reaction bodies are still `// TODO` placeholders)

### Comparison with lfc-generated code

**lfc generated:**
```c
LF_DEFINE_ACTION_STRUCT_VOID(Reactor_Ping, serve, LogicalAction, 1, 1, 0, 1);
LF_DEFINE_INPUT_STRUCT(Reactor_Ping, receive, 1, 0, size_t, 0);
LF_DEFINE_INPUT_STRUCT(Reactor_Ping, start, 1, 0, bool, 0);
LF_DEFINE_OUTPUT_STRUCT(Reactor_Ping, send, 1, size_t);
size_t pingsLeft;
size_t count;
```

**Our generated:**
```c
LF_DEFINE_ACTION_STRUCT_VOID(Reactor_Ping, serve, LogicalAction, 2, 1, 0, 1);
LF_DEFINE_STARTUP_STRUCT(Reactor_Ping, 1, 0);
LF_DEFINE_INPUT_STRUCT(Reactor_Ping, receive, 1, 0, int64_t, 0);
LF_DEFINE_OUTPUT_STRUCT(Reactor_Ping, send, 1, int64_t);
int64_t count;
int64_t pingsLeft;
```

- lfc generates `size_t` for all numeric state/parameter types
- We generate `int64_t` (mapped from MLIR `i64`)
- **Question:** Should rflow IR use `!rflow.size_t` as a distinct type, or should the backend map `i64` → `size_t` for reactor-uc targets?

## 12.05 UPDATE
- Add countInstanceOutputConnections: counts ConnectOps with given instance as source
- Add countInstanceInputSources: counts ConnectOps with given instance as dest
- Add emitDeploymentSource generating PingPongUc.c-style source file
- Add emitLFStart generating lf_start.c-style entry point

## 11.05 UPDATE
 - Link RFlowCodeGen into RFlowTargetReactorUC (used via rflow-translate --emit-reactor-uc)"
 - Add lib/rflow_code_generator with analysis functions (countTriggers,    countSources, countEffects, countDownstreams, countUpstreams)
 - Add countInputEffects and countOutputSources to RFlowCodeGen
 - All values now correctly computed from IR analysis: Values now derived from IR structure instead of being hardcoded

## 10.05 UPDATE
- Add `buffer`, `maxwait`, `link_left`, `link_right` to `ConnectOp`
```mlir
  rflow.connect @ping output(0) -> @pong input(0) : i64 {buffer = 10, maxwait = 100000000}
```

- Add `platform`, `logging`, `joining_policy`, `interface_tcp/uart/coap/s4noc/custom` to `InstanceOp`
```mlir
  rflow.instance @Ping as @ping {platform = "PICO", logging = "INFO"}
  rflow.instance @Pong as @pong {platform = "RIOT", joining_policy = "TIMER_ALIGNED"}
```

## 07.05 

- Properties:
  docs: http://micro-lf.org/documentation/annotations/
  deployment: fast, keepalive
  fed instancation: platform, logging, clock_sync, interface_x, joining_policy
  connect: @link, maxwait
  action: max_pending_events
  delayed connections: @buffer

- code generation:
  IR should provide analysis functions like counting number of downstreams, upstreams, oberservers, triggers, sources, ...
  Modular code-gen based on inherited classes.

## 06.05 UPDATE
- Add max_pending_events and min_spacing to ActionOp 
   ```mlir
    %serve = rflow.action @serve logical {min_spacing = 1000,max_pending_events = 20} : !rflow.action
  ```

- Add platform, fast, keepalive, timeout, build_type to DeploymentOp
  ```mlir
  rflow.deployment @Main attributes {platform = "NATIVE", fast = true, build_type = "RELEASE"} {
    ...
  }
  ```

## 04.05 UPDATE
- Add ReactorUC translation target (ReactorUC.cpp, TranslateRegistration.cpp)
- Add sym_name back to StateOp and ActionOp
- Update PingPong.mlir with @sym_name syntax for state and action

## 30.04.2026

Tauseef:
- [] Check `pest`, `melior`, and `cxx` Rust Crates for the front-end

Qunchao:
- [] Check LF's annotations and see how to integrate in the `rflow` dialect
  - [] Ask Tauseef/Tassilo to get a clearer view
- [] Check Tassilo's DATE paper and slides, get PingPong example to work with
the macros using the $\mu c$ library with all the timers and stuffs.
- [] If there is time, explore how to implemente a small backend to generate
the PingPong example.

## 29.04.2026 UPDATE
- ParameterOp now produces an SSA value (removes TypeAttr, uses result type)
- StateOp supports SSA value as init (via Variadic init_value operand)
- Update PingPong.mlir: %pingsLeft initialized from %count parameter
- Add scf.if/else to on_receive reaction.

## 28.04.2026

- [x] Check PingPong.mlir's change to the main reactor. Me and Tassilo decided not to use rflow.reactor with `main/federate` attribute, instead
let's use a separate op with only a name and a region called deployment.
- [x] The current implementation of connect is not really what I want here, in the parentheses there should be am attribute, in this case an integer
to point out the port index of the reactor, not the name.

## 20.04.2026

- [x] Check the [requirements](python/requirements.txt), which contains packages needed for documentation.
- [x] Try build the documentation, and take a look at `build/docs/sphinx/index.html`.
- [x] Add doxygen style comments for documentation in C++ files as you need.
- [x] New syntax of the IR, example:
  ```mlir
  rflow.reactor @name inputs(%in: !rflow.input<type>, ...) outputs(%out: !rflow.output<type>, ...)
  {
    %timer = rflow.timer(0, 1 sec) : !rflow.timer
    %state = rflow.state : type = 0 // initial value is optional, this needs custom assembly format
    %action = rflow.action.logical : !rflow.action // startup, shutdown, reset, physical 
                                                   // should also look like this and with this type
    
    // Following reactions would be for example
    rflow.reaction @start(%startup) {
      // Now everything is a value, so it could be used as arguments in reactions
      ...
    }
    rflow.reaction @do_something(%in, %timer) -> (%action, %out)
    {
      // This looks similar to what LF has now, different from before we have
      // yield and results from reaction operation, now we use values here, so
      // we could put the output operation inside the reaction for the same purpose
      ops ...
      rflow.output %value to %out : !rflow.output<type>
      // The operation you created for state could stay, but instead of symbol,
      // we use values
      rflow.store %value to %state : type
      // Other operations can be kept, but we need to remove some later when there's need
    }
    // For main/federate reactor, they doesn't have a signature, and we can add a UnitAttr
    // mark it as one of both types. And for instantiation of reactors, let's make the syntax
    // more similar to what LF has now, check below
    rflow.reactor() main/federate {
      rflow.instance @reactor_name as @instance_name

      rflow.connect @instance_name.output("index of output port") -> @instance_name.input("index of input port") : type
    }
  }
  ```
  The main changes:
  - Everything is a value, including timer, state, action, etc...
  - Try model the [PingPong example](https://github.com/lf-lang/reactor-uc/blob/main/benchmarks/src/PingPongUc.lf) in `reactor-uc`.

# Archived

## !!! Check the new structure of this repository !!!

## Build

- [x] Rebuild LLVM with following extra configurations
```bash
-DPython_EXECUTABLE="$VENV_DIR/bin/python" \
-DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
-DMLIR_ENABLE_BINDINGS_PYTHON=ON \
-DMLIR_ENABLE_EXECUTION_ENGINE=ON \
-DLLVM_BUILD_TOOLS=ON \
-DMLIR_BUILD_MLIR_C_DYLIB=ON \
-DLLVM_OPTIMIZED_TABLEGEN=ON
```
- [x] Check the [requirements](python/requirements.txt)
- [x] Rebuild the project with following extra configurations (!!! Use C++ standard 20!!!)
```bash
DPython_EXECUTABLE="$VENV_DIR/bin/python" \
-DPython3_EXECUTABLE="$VENV_DIR/bin/python3" \
-DMLIR_ENABLE_BINDINGS_PYTHON=ON \
-DMLIR_PYTHON_PACKAGE_PREFIX=mlir_rflow \
-DMLIR_BINDINGS_PYTHON_INSTALL_PREFIX=mlir_rflow \
-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

## Dialect design

- [x] Rebase to LLVM-21.1.8 (`git checkout llvmorg-21.1.8`)
- [ ] Most importantly, write comments all the time!
- [ ] Follow the naming and programming convention as `dfg-mlir`.
- [x] Some of your transformations should go to verifier in `Ops.cpp`. (I'll check later)
- [ ] Some operations can be implemented more compact
  - [x] For instance, `elapsed_logical` and `elapsed_physical` can be implemented as `elapsed` with an attribute and similar
  - [x] New trigger operation, put startup/timer/shutdown into one operation with enums attributes.

## Tests

- [x] Double check the test files, make sure it follows the latest syntax
- [x] Check how LIT test work in llvm repository (Ask ChatGPT)
  - [x] merge error tests into one with LIT check
  - [x] change the name of test files to highlight the meaning of the test, e.g. remove the `test_` prefix
- [x] And maybe, update the tests following that rules
- [x] Think of a graph that will use all your features and see if there is any syntax errors.

## Passes

- [x] As above, think about rewriting the current transformations into verifier, transformation should `TRANSFORM` code!
- [x] Passes should always has its own file (folder for conversions), the current structure is really against the practical manner.
- [x] `Passes.cpp` no need to exist
- [x] `DCE` can be implemented as canonicalization, check how MLIR does it (`getCanonicalizationPatterns()`)
- [x] `DumpReactors` should be implemented as `Translation` (check `lib/Target`)

## Expected IR

I don't think `input` and `output` operations are needed, the trigger of input can be simply encoded in the input list?

``` SSA (Single Static Assignment)
rflow.reactor @Sender() -> (%out: !rflow.output<i32>)
{
  rflow.trigger @Init startup
  rflow.trigger @Timer timer (0, 1 sec)
  rflow.trigger @End shutdown
  // rflow.timer @t(0, 1 sec)
  %value = rflow.reaction @send() -> i32
  {
    %cst0 = arith.constant 0 : i32
    rflow.yield %c : i32 // check scf.yield
  } {sources = [@Timer]}
  rflow.output %value to %out : i32 // check dfg
}
rflow.reactor @Receiver(%in: !rflow.input<i32>)
{
  rflow.timer @t(0, 1 sec)
  rflow.reaction @receive(%in)
  {
    %read = rflow.input/read %in : i32
    rflow.print %read : i32
  }
}
// Think about how to make sure there is only one main reactor as top graph
rflow.reactor @Main()
{
  // I found @ReactorName as @ReactionName very confusing
  %data = rflow.instance @send of @Sender() : () -> i32
  rflow.instance @receive of @Receiver : (%data) -> ()
}
```
- [x]Add !rflow.input<T> and !rflow.output<T>
- [x]Generate SSA value：%value = rflow.reaction @send() -> i32 { ... }
- [x]rflow.return → rflow.yield
- [x]Add rflow.output %value to %out op
- [x]Remove the rflow.input / rflow.output declaration op.
- [x]Instance syntax change
