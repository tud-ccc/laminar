mod ffi;
mod pipeline;

use clap::{Parser as ArgParser, ValueEnum};
use melior::ir::operation::OperationLike;
use miette::{IntoDiagnostic, miette};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::{fs, process, fs::File};
use std::fs::OpenOptions;
use std::io::prelude::*;


use ulf_parser::{ir, ULFParser};

#[derive(ArgParser)]
#[clap(version, about = "uLF compiler")]
struct Args {
    /// Input .ulf source file
    #[clap(required = true, value_parser)]
    filename: PathBuf,

    /// Output file (default: <stem>.o, or executable when --runtime is given).
    /// With --emit reactor-uc: the directory to write src-gen/ to (default: .)
    #[clap(short = 'o', long)]
    output: Option<PathBuf>,

    /// What to produce
    #[clap(long, value_enum, default_value_t = Emit::Binary)]
    emit: Emit,

    /// Number of scheduler cores
    #[clap(long, default_value_t = 2)]
    cores: usize,

    /// Scheduler algorithm: greedy | load-filling | external
    #[clap(long, default_value = "load-filling")]
    scheduler: String,

    /// Path to external scheduler binary (required when --scheduler=external)
    #[clap(long, default_value = "")]
    external_scheduler: String,

    /// Extra object files to link with (triggers linking step)
    #[clap(long = "runtime")]
    runtime: Option<PathBuf>,

    /// Enable sync-point debug tracing (prints every signal/await to stderr)
    #[clap(long, default_value_t = false)]
    debug_sync: bool,
}

#[derive(Clone, Copy, PartialEq, Eq, ValueEnum)]
enum Emit {
    /// Static schedule (RFlow -> QSRIR -> LLVM), linked into an executable
    Binary,
    /// reactor-uc C code in src-gen/<deployment>/, to build with reactor-uc
    ReactorUc,
}

fn main() {
    if let Err(e) = run() {
        eprintln!("{e:?}");
        process::exit(1);
    }
}

fn run() -> miette::Result<()> {
    let args = Args::parse();
    let input_path = &args.filename;
    let stem = input_path.file_stem().unwrap_or_default();

    // Decide output paths up front.
    let obj_path = std::env::temp_dir().join(format!("laminar_{}.o", stem.to_string_lossy()));
    let exe_path = args
        .output
        .clone()
        .unwrap_or_else(|| input_path.with_extension(""));

    // Temp files for reaction bodies (cleaned up at end).
    let bodies_c = std::env::temp_dir().join(format!("laminar_{}_bodies.c", stem.to_string_lossy()));
    let bodies_ll = std::env::temp_dir().join(format!("laminar_{}_bodies.ll", stem.to_string_lossy()));
    
    // temp runtime file, in-case the user did not specify one
    let runtime = std::env::temp_dir().join("laminar_runtime.c");

    // ── Parse ────────────────────────────────────────────────────────────────
    let mut parser = ULFParser::new(input_path.clone());
    let src = parser.load_source(input_path)?.to_string();
    let ast = ULFParser::parse_source(&src, &input_path.display().to_string())?;
    let expanded = ULFParser::elaborate(&ast, &input_path.display().to_string(), &src)?;

    // ── Build MLIR module ────────────────────────────────────────────────────
    let context = ir::get_context();
    unsafe { ffi::registerDialects(context.to_raw()) };

    let module = ir::model_to_mlir(&expanded, &context);
    if !module.as_operation().verify() {
        return Err(miette!("IR emission produced invalid MLIR"));
    }

    if args.emit == Emit::ReactorUc {
        if let Some(dir) = &args.output {
            fs::create_dir_all(dir).into_diagnostic()?;
            std::env::set_current_dir(dir).into_diagnostic()?;
        }
        pipeline::emit_reactor_uc(&module).into_diagnostic()?;
        return Ok(());
    }

    // ── Step 2: emit reaction bodies as C (must happen before RFlow→QSRIR
    //            because the transform discards rflow::ReactorOp/ReactionOp) ──
    let bodies_c_src = pipeline::emit_reaction_bodies(&module).into_diagnostic()?;
    fs::write(&bodies_c, &bodies_c_src).into_diagnostic()?;

    // ── Step 3: compile C reaction bodies → LLVM IR (clang subprocess) ───────
    compile_c_to_ll(&bodies_c, &bodies_ll)?;

    // ── Step 4: RFlow → QSRIR ────────────────────────────────────────────────
    pipeline::run_rflow_to_qsrir(&module, args.cores, &args.scheduler, &args.external_scheduler).into_diagnostic()?;

    let qsrir_operation = module.as_operation();
    println!("{}", qsrir_operation);

    // ── Step 5: QSRIR → MLIR ─────────────────────────────────────────────────
    pipeline::run_qsrir_to_mlir(&module).into_diagnostic()?;
        
    // ── Step 6: MLIR → LLVM dialect ──────────────────────────────────────────
    pipeline::run_mlir_to_llvm(&module).into_diagnostic()?;

    // ── Step 7: inject reaction bodies ───────────────────────────────────────
    pipeline::inject_reaction_bodies(&module, &bodies_ll).into_diagnostic()?;

    // ── Step 8: emit object file (in-process) ─────────────────────────────────
    pipeline::emit_to_object_file(&module, &obj_path).into_diagnostic()?;

    // ── Step 9: link (subprocess, only when --runtime is given) ───────────────
    let runtime_path = match args.runtime {
        Some(value) => value,
        None => {
            static LONG_STRING: &'static str = include_str!("../src/external/runtime.c");
            
            if Path::new(&runtime).exists() {
              fs::remove_file(&runtime).unwrap();
            }

            File::create(&runtime).unwrap();
            let mut file = OpenOptions::new()
                    //.create_new(true)
                    .write(true)
                    .append(true)
                    .open(&runtime)
                    .unwrap();

            if let Err(e) = write!(file, "{}", LONG_STRING) {
                eprintln!("Couldn't write to file: {}", e);
            }

            runtime
        }
    };
    link(&obj_path, &runtime_path, &exe_path, args.cores, args.debug_sync)?;
    let _ = fs::remove_file(&obj_path);

    println!("Finished!");

    // Clean up temp files.
    let _ = fs::remove_file(&bodies_c);
    let _ = fs::remove_file(&bodies_ll);

    Ok(())
}

fn compile_c_to_ll(c_path: &Path, ll_path: &Path) -> miette::Result<()> {
    let status = Command::new("clang")
        .args(["-x", "c", "-S", "-emit-llvm", "-O3", "-fomit-frame-pointer", "-fPIC"])
        .arg(c_path)
        .arg("-o")
        .arg(ll_path)
        .stderr(Stdio::inherit())
        .status()
        .into_diagnostic()?;
    if !status.success() {
        return Err(miette!("clang failed while compiling reaction bodies"));
    }
    Ok(())
}

fn link(obj: &Path, runtime: &PathBuf, output: &Path, cores: usize, debug_sync: bool) -> miette::Result<()> {
    let mut cmd = Command::new("clang");
    cmd.arg(obj)
        .arg(runtime)
        .arg(format!("-DCORES={cores}"));
    if debug_sync {
        cmd.arg("-DRFLOW_DEBUG_SYNC");
    }
    let status = cmd
        .arg("-o")
        .arg(output)
        .arg("-lm")
        .arg("-lpthread")
        .stderr(Stdio::inherit())
        .status()
        .into_diagnostic()?;
    if !status.success() {
        return Err(miette!("clang failed during linking"));
    }
    Ok(())
}
