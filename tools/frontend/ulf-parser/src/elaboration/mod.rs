//! Bank expansion as an AST-to-AST transformation consumed by MLIR emission.
//!
//! Call after validation. The result is an ordinary `Model` that passes the
//! same `validation::validate` again; generated nodes keep the source
//! locations of the declarations they come from.
mod expansion;

pub use expansion::{member_name, ElabContext, Elaborate, Elaborated};

use crate::ast::*;
use crate::validation::ast_validation::ValidationError;

/// Upper bound on elaboration rounds; a guard, not a language limit.
pub const MAX_ROUNDS: usize = 16;

/// Validation must succeed first. Each round elaborates the model recursively
/// and validates the result with the same rules, until no expandable construct
/// is left. Banks need one round; later constructs may expand into constructs
/// that need another. Errors of independent scopes are collected.
pub fn elaborate<'src>(model: &Model<'src>) -> Elaborated<Model<'src>> {
    elaborate_rounds(model).map(|(model, _)| model)
}

/// `elaborate`, also returning the number of rounds it took.
pub fn elaborate_rounds<'src>(model: &Model<'src>) -> Elaborated<(Model<'src>, usize)> {
    elaborate_traced(model).map(|e| (e.model, e.rounds))
}

/// The result of `elaborate_traced`.
pub struct Elaboration<'src> {
    pub model: Model<'src>,
    pub rounds: usize,
    /// The recursive calls of every round, then that round's validation.
    pub trace: Vec<String>,
}

/// `elaborate`, also recording which node elaborated what in each round.
pub fn elaborate_traced<'src>(model: &Model<'src>) -> Elaborated<Elaboration<'src>> {
    let mut current = model.clone();
    let mut trace = Vec::new();
    for round in 1..=MAX_ROUNDS {
        trace.push(format!("round {round}"));
        let mut cx = ElabContext::new(&current);
        let next = current.elaborate(&mut cx);
        trace.extend(cx.trace.into_iter().map(|line| format!("  {line}")));
        current = next?;
        let errors = crate::validation::validate(&current);
        let failed = errors.iter().filter(|e| e.is_error()).count();
        trace.push(format!(
            "  validate(): {failed} error(s), {} warning(s)",
            errors.len() - failed
        ));
        if failed > 0 {
            return Err(errors);
        }
        let done = is_elaborated(&current);
        trace.push(format!("  is_elaborated(): {done}"));
        if done {
            return Ok(Elaboration {
                model: current,
                rounds: round,
                trace,
            });
        }
    }
    Err(vec![ValidationError {
        message: format!("elaboration did not finish within {MAX_ROUNDS} rounds"),
        span: None,
        label: None,
        help: Some("an expandable construct keeps producing new expandable constructs".into()),
        severity: miette::Severity::Error,
    }])
}

/// Whether nothing expandable is left; emission requires this. Today only
/// banks are expandable.
pub fn is_elaborated(model: &Model<'_>) -> bool {
    let instances = model
        .reactors
        .iter()
        .flat_map(|r| &r.body)
        .filter_map(|b| match b {
            ReactorBodyItem::Instantiation(i) => Some(i),
            _ => None,
        })
        .chain(
            model
                .deployment
                .iter()
                .flat_map(|d| &d.body)
                .filter_map(|b| match b {
                    DeploymentBodyItem::Instantiation(i) => Some(i),
                    _ => None,
                }),
        );
    instances.into_iter().all(|i| i.width.is_none())
}

#[cfg(test)]
mod tests;
