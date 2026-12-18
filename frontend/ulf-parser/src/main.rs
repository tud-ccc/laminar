use clap::Parser as ArgParser;
use std::{path::PathBuf, process};

use ulf_parser::{stages::Stage, ULFParser};

#[derive(ArgParser)]
#[clap(version, long_about = None)]
struct Args {
    #[clap(required = true, value_parser)]
    filename: PathBuf,
    /// Print every pipeline stage (AST, elaboration calls, MLIR) instead of the MLIR.
    #[clap(long)]
    stages: bool,
    /// Print only this stage of --stages.
    #[clap(long, value_enum)]
    stage: Option<Stage>,
}

fn main() {
    if let Err(e) = run() {
        eprintln!("{e:?}");
        process::exit(1);
    }
}

fn run() -> miette::Result<()> {
    let args = Args::parse();
    let input_path = args.filename;

    eprintln!("[1/2] Parsing ...");

    let mut parser = ULFParser::new(input_path.clone());
    let src = parser.load_source(&input_path)?.to_string();
    if args.stages || args.stage.is_some() {
        let stages = ulf_parser::stages::run(&src, &input_path.display().to_string())?;
        match args.stage {
            Some(stage) => print!("{}", stages.stage(stage)),
            None => print!("{}", stages.text),
        }
        // Fail when the stages shown include the one that stopped.
        return match stages.stopped {
            Some((at, errors)) if args.stage.map_or(true, |stage| stage >= at) => {
                Err(miette::miette!(
                    "compilation stopped at stage {} after {errors} error(s)",
                    at.name()
                ))
            }
            _ => Ok(()),
        };
    }
    let ast = ULFParser::parse_source(&src, &input_path.display().to_string())?;
    let expanded = ULFParser::elaborate(&ast, &input_path.display().to_string(), &src)?;
    let mlir = ULFParser::ast_to_mlir(&expanded)?;

    println!("{mlir}");
    eprintln!("[2/2] Success ✓ ...");
    Ok(())
}
