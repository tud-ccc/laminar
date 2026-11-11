//! Bank expansion as an AST-to-AST transformation consumed by MLIR emission.
//!
//! Call after validation. The result is an ordinary `Model` that passes the
//! same `validation::validate` again; generated nodes keep the source
//! locations of the declarations they come from.
mod expansion;

pub use expansion::{ElabContext, Elaborate, Elaborated};

use crate::ast::*;

/// Validation must succeed first. Elaborates the model recursively, then
/// validates the result with the same rules. Errors of independent scopes are
/// collected.
pub fn elaborate<'src>(model: &Model<'src>) -> Elaborated<Model<'src>> {
    let expanded = model.elaborate(&mut ElabContext::new(model))?;
    let errors = crate::validation::validate(&expanded);
    if errors.iter().any(|e| e.is_error()) {
        Err(errors)
    } else {
        Ok(expanded)
    }
}

/// Emission requires a model without banks. One round expands every bank
/// today; later constructs may need further rounds.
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
