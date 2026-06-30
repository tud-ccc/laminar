// main.rs
#[macro_use]
extern crate pest_derive;
extern crate from_pest;
#[macro_use]
extern crate pest_ast;
extern crate pest;

use clap::Parser as ArgParser;

#[derive(ArgParser)]
#[clap(version, long_about = None)]
struct Args {
    #[clap(required = true, value_parser)]
    filename: PathBuf,
}

use std::{fs, path::PathBuf, process};

//use miette::{miette, IntoDiagnostic, NamedSource, WrapErr};
use from_pest::FromPest;
use miette::{IntoDiagnostic, WrapErr};
use pest::Parser;
use pest_derive::*;

#[derive(Parser)]
#[grammar = "grammar/linguafranca.pest"]
struct LfParser;

mod ast;
mod ir;
mod validation;
use melior::ir::operation::OperationLike;

fn main() {
    if let Err(e) = run() {
        eprintln!("{e:?}");
        process::exit(1);
    }
}

fn run() -> miette::Result<()> {
    use crate::ast::Model;
    use crate::validation::ast_validation::validate;
    let args = Args::parse();
    let input_path = PathBuf::from(&args.filename);

    let src = fs::read_to_string(&input_path)
        .into_diagnostic()
        .wrap_err_with(|| format!("could not read `{}`", input_path.display()))?;

    eprintln!("[1/2] Parsing ...");

    let mut parsed = LfParser::parse(Rule::model, &src)
        .map_err(|e| e.into_miette())
        .map_err(miette::Report::from)?;

    // eprintln!("{:#?}",parsed);
    let ast = Model::from_pest(&mut parsed).expect("Error creating ast!");
    let errors = validate(&ast);
    let context = ir::get_context();
    let module = ir::model_to_mlir(&ast, &context);

    let flags = melior::ir::operation::OperationPrintingFlags::new()
        .enable_debug_info(true, /* pretty_form */ false);
    println!(
        "{}",
        module.as_operation().to_string_with_flags(flags).unwrap()
    );
    eprintln!("[2/2] Success ✓ ...");
    Ok(())
}
