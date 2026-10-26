extern crate from_pest;
extern crate pest_derive;
#[macro_use]
extern crate pest_ast;
extern crate pest;

use std::{
    fs,
    path::{Path, PathBuf},
};

use from_pest::FromPest;
use miette::{IntoDiagnostic, NamedSource, WrapErr};
use pest::Parser;
use pest_derive::*;
use std::collections::HashMap;

#[derive(Parser)]
#[grammar = "grammar/linguafranca.pest"]
pub struct LfParser;

pub mod ast;
pub mod elaboration;
pub mod ir;
pub mod validation;

use melior::ir::operation::OperationLike;

/// Caches source files and provides entry points for parsing.
///
/// Because `ast::Model<'a>` borrows from the source string, models cannot be
/// cached inside this struct.  Use `load_source` to obtain a `&str`, then pass
/// it to `ULFParser::parse_source`.
pub struct ULFParser {
    pub main_file: PathBuf,
    sources: HashMap<PathBuf, String>,
}

impl ULFParser {
    pub fn new(main_file: PathBuf) -> Self {
        Self {
            main_file,
            sources: HashMap::new(),
        }
    }

    /// Reads `path` from disk (if not already cached) and returns a reference
    /// to the cached source string.
    pub fn load_source(&mut self, path: &Path) -> miette::Result<&str> {
        if !self.sources.contains_key(path) {
            let src = fs::read_to_string(path)
                .into_diagnostic()
                .wrap_err_with(|| format!("could not read `{}`", path.display()))?;
            self.sources.insert(path.to_path_buf(), src);
        }
        Ok(self.sources.get(path).unwrap())
    }

    /// Parse and validate a source string, returning an AST model whose
    /// lifetime is tied to `src`.
    pub fn parse_source<'a>(src: &'a str, name: &str) -> miette::Result<ast::Model<'a>> {
        use crate::ast::Model;
        use crate::validation::ast_validation::validate;

        let mut parsed = LfParser::parse(Rule::model, src).map_err(|e| {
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
            miette::Report::new(error).with_source_code(NamedSource::new(name, src.to_string()))
        })?;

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
                    .with_source_code(NamedSource::new(name, src.to_string())),
                );
            }
        }

        let ast = Model::from_pest(&mut parsed)
            .map_err(|e| miette::miette!("AST construction failed for {}: {:?}", name, e))?;

        let mut diagnostics = validate(&ast);
        diagnostics.extend(validation::emission_checks::validate(&ast));

        let count = report_diagnostics(diagnostics, name, src, &mut std::io::stderr());
        if count > 0 {
            return Err(miette::miette!(
                "compilation stopped after {count} error(s)"
            ));
        }

        Ok(ast)
    }

    /// Expand a validated AST and report diagnostics with the original source.
    pub fn elaborate<'a, 'src>(
        ast: &'a ast::Model<'src>,
        name: &str,
        src: &str,
    ) -> miette::Result<elaboration::ElaboratedModel<'a, 'src>> {
        elaboration::elaborate(ast).map_err(|diagnostics| {
            let count = report_diagnostics(diagnostics, name, src, &mut std::io::stderr());
            miette::miette!("compilation stopped after {count} error(s)")
        })
    }

    /// Emit MLIR text from a checked expansion plan.
    pub fn ast_to_mlir(expanded: &elaboration::ElaboratedModel<'_, '_>) -> miette::Result<String> {
        let context = ir::get_context();
        let module = ir::model_to_mlir(expanded, &context);
        if !module.as_operation().verify() {
            return Err(miette::miette!(
                "IR emission produced invalid MLIR; see MLIR diagnostics above"
            ));
        }

        let flags =
            melior::ir::operation::OperationPrintingFlags::new().enable_debug_info(true, false);
        module
            .as_operation()
            .to_string_with_flags(flags)
            .into_diagnostic()
    }
}

pub fn report_diagnostics(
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
