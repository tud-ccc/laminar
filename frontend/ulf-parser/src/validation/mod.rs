pub mod ast_validation;
mod cycles;
pub mod emission_checks;

use crate::ast::Model;
use ast_validation::ValidationError;

/// The one validation entry point. It runs on the parsed AST and again on the
/// elaborated AST, so the second run also checks the elaboration itself.
pub fn validate(model: &Model<'_>) -> Vec<ValidationError> {
    let mut errors = ast_validation::validate(model);
    errors.extend(cycles::validate(model));
    errors.extend(emission_checks::validate(model));
    errors
}
