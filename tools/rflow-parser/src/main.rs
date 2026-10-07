// main.rs
extern crate from_pest;
extern crate pest_derive;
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
use miette::{IntoDiagnostic, NamedSource, WrapErr};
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

    let mut parsed = LfParser::parse(Rule::model, &src).map_err(|e| {
        let (start, end) = match e.location {
            pest::error::InputLocation::Pos(p) => (p, p),
            pest::error::InputLocation::Span((start, end)) => (start, end),
        };
        let error = validation::ast_validation::ValidationError {
            message: format!("syntax error: {}", e.variant.message()),
            span: Some((start, end)),
            label: Some((start, end - start).into()),
            help: Some(
                "use the current uLF grammar: named reactors, deployment, and two timer arguments"
                    .into(),
            ),
        };
        miette::Report::new(error).with_source_code(NamedSource::new(
            input_path.display().to_string(),
            src.clone(),
        ))
    })?;

    // Check numeric tokens before derived AST conversions can unwrap overflow.
    for pair in parsed.clone().flatten() {
        let invalid = match pair.as_rule() {
            Rule::integer => pair.as_str().parse::<u64>().is_err(),
            Rule::signed_int => pair.as_str().parse::<i64>().is_err(),
            Rule::signed_float => pair
                .as_str()
                .parse::<f64>()
                .map_or(true, |v| !v.is_finite()),
            _ => false,
        };
        if invalid {
            return Err(
                miette::Report::new(validation::ast_validation::ValidationError::at(
                    "numeric literal is out of range",
                    pair.as_span(),
                ))
                .with_source_code(NamedSource::new(
                    input_path.display().to_string(),
                    src.clone(),
                )),
            );
        }
    }

    // eprintln!("{:#?}",parsed);
    let ast = Model::from_pest(&mut parsed).map_err(|e| {
        miette::miette!(
            "AST construction failed for {}: {:?}",
            input_path.display(),
            e
        )
    })?;
    let mut errors = validate(&ast);
    errors.extend(validation::emission_checks::validate(&ast));
    if !errors.is_empty() {
        let count = errors.len();
        for error in errors {
            eprintln!(
                "{:?}",
                miette::Report::new(error).with_source_code(NamedSource::new(
                    input_path.display().to_string(),
                    src.clone()
                ),)
            );
        }
        return Err(miette::miette!(
            "compilation stopped after {count} error(s)"
        ));
    }
    let context = ir::get_context();
    let module = ir::model_to_mlir(&ast, &context);
    if !module.as_operation().verify() {
        return Err(miette::miette!(
            "IR emission produced invalid MLIR for {}; see MLIR diagnostics above",
            input_path.display()
        ));
    }

    let flags = melior::ir::operation::OperationPrintingFlags::new()
        .enable_debug_info(true, /* pretty_form */ false);
    println!(
        "{}",
        module
            .as_operation()
            .to_string_with_flags(flags)
            .into_diagnostic()?
    );
    eprintln!("[2/2] Success ✓ ...");
    Ok(())
}
