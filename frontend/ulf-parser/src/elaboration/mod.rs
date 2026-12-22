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
    let mut current = model.clone();
    for round in 1..=MAX_ROUNDS {
        current = current.elaborate(&mut ElabContext::new(&current))?;
        let errors = crate::validation::validate(&current);
        if errors.iter().any(|e| e.is_error()) {
            return Err(errors);
        }
        if is_elaborated(&current) {
            return Ok((current, round));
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
