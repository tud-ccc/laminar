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
            severity: miette::Severity::Error,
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
    let mut diagnostics = validate(&ast);
    diagnostics.extend(validation::emission_checks::validate(&ast));
    let count = report_diagnostics(
        diagnostics,
        &input_path.display().to_string(),
        &src,
        &mut std::io::stderr(),
    );
    if count > 0 {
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

/// Prints diagnostics in collection order and returns the number of errors.
/// Warnings are printed too, but only errors stop compilation.
fn report_diagnostics(
    diagnostics: Vec<validation::ast_validation::ValidationError>,
    path: &str,
    src: &str,
    out: &mut impl std::io::Write,
) -> usize {
    let mut count = 0;
    for diagnostic in diagnostics {
        count += usize::from(diagnostic.is_error());
        let report = miette::Report::new(diagnostic)
            .with_source_code(NamedSource::new(path, src.to_string()));
        let _ = writeln!(out, "{report:?}");
    }
    count
}

#[cfg(test)]
mod tests {
    use super::report_diagnostics;
    use crate::validation::ast_validation::ValidationError;
    use miette::Diagnostic;

    const SRC: &str = "reactor Main { }";

    fn located(message: &str) -> ValidationError {
        let span = pest::Span::new(SRC, 8, 12).unwrap();
        ValidationError::at(message, span).help(format!("help for {message}"))
    }

    fn render(diagnostics: Vec<ValidationError>) -> (usize, String) {
        let mut out = Vec::new();
        let count = report_diagnostics(diagnostics, "example.ulf", SRC, &mut out);
        (count, String::from_utf8(out).unwrap())
    }

    #[test]
    fn severity_defaults_to_error() {
        let error = located("first");
        assert!(error.is_error());
        assert_eq!(error.severity(), Some(miette::Severity::Error));
        let warning = located("second").warning();
        assert!(!warning.is_error());
        assert_eq!(warning.severity(), Some(miette::Severity::Warning));
    }

    #[test]
    fn warning_keeps_message_location_and_help() {
        let warning = located("unused").warning();
        let labels: Vec<_> = warning.labels().unwrap().collect();
        assert_eq!(labels.len(), 1);
        assert_eq!(labels[0].label(), Some("unused"));
        assert_eq!((labels[0].offset(), labels[0].len()), (8, 4));
        assert_eq!(
            Diagnostic::help(&warning).unwrap().to_string(),
            "help for unused"
        );
    }

    #[test]
    fn warnings_only_do_not_stop_compilation() {
        let (count, out) = render(vec![located("w1").warning(), located("w2").warning()]);
        assert_eq!(count, 0);
        assert!(out.contains("w1") && out.contains("w2"), "{out}");
        assert!(out.contains("example.ulf"), "{out}");
        assert!(out.contains("help for w1"), "{out}");
    }

    #[test]
    fn errors_and_warnings_keep_collection_order() {
        let (count, out) = render(vec![located("e1"), located("w1").warning(), located("e2")]);
        assert_eq!(count, 2);
        let positions: Vec<_> = ["e1", "w1", "e2"]
            .iter()
            .map(|m| out.find(&format!("help for {m}")).unwrap())
            .collect();
        assert!(positions.windows(2).all(|p| p[0] < p[1]), "{out}");
    }

    #[test]
    fn no_diagnostics_no_output() {
        assert_eq!(render(Vec::new()), (0, String::new()));
    }
}
