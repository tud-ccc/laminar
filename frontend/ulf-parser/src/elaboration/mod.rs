//! Bank and multiport connection expansion consumed by MLIR emission.
//!
//! Call after AST validation. Source nodes remain borrowed so parameter
//! assignments, annotations, delays and source locations are not lost.
mod expansion;
mod model;

pub use expansion::{expand_scope, ElaborateInstances, SourceItem};
pub use model::{
    BodyItem, Channel, EffectiveConnection, EffectiveInstance, EffectivePort, ElaboratedModel,
    Endpoint, Instance, Scope,
};

use crate::ast::*;
use crate::validation::ast_validation::ValidationError;

/// AST validation must succeed first. Errors of independent scopes are
/// collected before emission.
pub fn elaborate<'a, 'src>(
    model: &'a Model<'src>,
) -> Result<ElaboratedModel<'a, 'src>, Vec<ValidationError>> {
    let mut errors = Vec::new();
    let mut reactors = Vec::new();
    for reactor in &model.reactors {
        errors.extend(bank_reaction_references(reactor));
        let items: Vec<_> = reactor
            .body
            .iter()
            .map(|item| match item {
                ReactorBodyItem::Instantiation(i) => SourceItem::Instance(i),
                ReactorBodyItem::Connection(c) => SourceItem::Connection(c),
                other => SourceItem::Other(other),
            })
            .collect();
        let params = reactor.params.iter().flat_map(|p| &p.params);
        let reserved = params
            .map(|p| p.name.value)
            .chain(reactor.body.iter().filter_map(declared_name));
        match expand_scope(model, &items, reserved) {
            Ok(scope) => reactors.push(scope),
            Err(scope_errors) => errors.extend(scope_errors),
        }
    }
    let deployment = model.deployment.as_ref().and_then(|d| {
        let items: Vec<_> = d
            .body
            .iter()
            .map(|item| match item {
                DeploymentBodyItem::Instantiation(i) => SourceItem::Instance(i),
                DeploymentBodyItem::Connection(c) => SourceItem::Connection(c),
            })
            .collect();
        expand_scope(model, &items, [])
            .map_err(|scope_errors| errors.extend(scope_errors))
            .ok()
    });
    if errors.is_empty() {
        let expanded = ElaboratedModel {
            source: model,
            reactors,
            deployment,
        };
        let errors = crate::validation::emission_checks::validate_elaborated(&expanded);
        if errors.is_empty() {
            Ok(expanded)
        } else {
            Err(errors)
        }
    } else {
        Err(errors)
    }
}

/// Non-instance names a generated member name must not collide with.
fn declared_name<'src>(item: &ReactorBodyItem<'src>) -> Option<&'src str> {
    match item {
        ReactorBodyItem::InputPort(p) => Some(p.name.value),
        ReactorBodyItem::OutputPort(p) => Some(p.name.value),
        ReactorBodyItem::StateVar(s) => Some(s.name.value),
        ReactorBodyItem::Timer(t) => Some(t.name.value),
        ReactorBodyItem::Action(a) => Some(a.name.value),
        ReactorBodyItem::Reaction(r) => r.name.as_ref().map(|n| n.value),
        _ => None,
    }
}

/// Reaction sources, observers and effects cannot name a whole bank yet.
fn bank_reaction_references(reactor: &Reactor<'_>) -> Vec<ValidationError> {
    let is_bank = |name: &str| {
        reactor.body.iter().any(|item| {
            matches!(item, ReactorBodyItem::Instantiation(i)
                if i.width.is_some() && i.instance.value == name)
        })
    };
    let mut errors = Vec::new();
    for item in &reactor.body {
        let ReactorBodyItem::Reaction(r) = item else {
            continue;
        };
        let references = r
            .sources
            .iter()
            .filter_map(|s| match s {
                TriggerRef::Var(v) => Some(v),
                _ => None,
            })
            .chain(r.observers.iter().flat_map(|o| &o.value))
            .chain(r.effects.iter().flat_map(|e| &e.value));
        for reference in references {
            let id = match reference {
                VarRef::Simple(s) => Some(&s.name),
                VarRef::Dotted(d) => Some(&d.container),
                VarRef::Interleaved(i) => i.container.as_ref(),
            };
            if let Some(id) = id.filter(|id| is_bank(id.value)) {
                errors.push(
                    ValidationError::at(
                        format!(
                            "reaction reference to bank `{}` is not supported by elaboration yet",
                            id.value
                        ),
                        id.span,
                    )
                    .help("the first version expands bank connections only; use explicit scalar instances for reaction references"),
                );
            }
        }
    }
    errors
}

#[cfg(test)]
mod tests;
