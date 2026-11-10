//! Bank and multiport connection expansion consumed by MLIR emission.
//!
//! Call after AST validation. Source nodes remain borrowed so parameter
//! assignments, annotations, delays and source locations are not lost.
mod expansion;
mod model;

pub use expansion::{ElabContext, Elaborate};
pub use model::{
    BodyItem, Channel, EffectiveConnection, EffectiveInstance, EffectivePort, ElaboratedModel,
    Endpoint, Instance, Scope,
};

use crate::ast::*;
use crate::validation::ast_validation::ValidationError;

/// AST validation must succeed first. Elaborates the model recursively, then
/// revalidates the result. Errors of independent scopes are collected.
pub fn elaborate<'a, 'src>(
    model: &'a Model<'src>,
) -> Result<ElaboratedModel<'a, 'src>, Vec<ValidationError>> {
    let expanded = model.elaborate(&mut ElabContext::new(model))?;
    let errors = crate::validation::emission_checks::validate_elaborated(&expanded);
    if errors.is_empty() {
        Ok(expanded)
    } else {
        Err(errors)
    }
}

#[cfg(test)]
mod tests;
