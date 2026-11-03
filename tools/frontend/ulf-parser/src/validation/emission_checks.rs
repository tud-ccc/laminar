//! Checks that require both lexical scope and the frontend's current capabilities.
use super::ast_validation::ValidationError;
use crate::ast::*;
use crate::ir::type_ref_to_mlir;
use std::collections::BTreeMap;

// Types match emitted SSA values, including wrappers for ports and actions.
// None preserves a declaration whose type is invalid, avoiding cascading errors.
type Scope<'a> = BTreeMap<&'a str, Option<String>>;

mod checks;
mod connection;
mod nodes;

use checks::{check_type, initializer, supported_type, typed_initializer, width};

/// Read-only model, instances and values visible at the current validation position.
struct ValidationContext<'scope, 'ast> {
    model: &'ast Model<'ast>,
    instances: &'scope BTreeMap<&'ast str, &'ast Instantiation<'ast>>,
    scope: &'scope Scope<'ast>,
    reactor_name: Option<&'ast Identifier<'ast>>,
}

/// Collects emission diagnostics without changing the AST or stopping at the first error.
trait ValidateForEmission {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_>,
        errors: &mut Vec<ValidationError>,
    );
}

pub fn validate<'a>(model: &'a Model<'a>) -> Vec<ValidationError> {
    let mut errors = Vec::new();
    for u in &model.use_decls {
        for m in &u.modules {
            errors.push(ValidationError::at(
                "import resolution is not implemented by frontend emission",
                m.name.span,
            ));
        }
    }
    let mut reactor_names = BTreeMap::new();
    for r in &model.reactors {
        let Some(name) = &r.name else {
            errors.push(ValidationError { message: "anonymous reactors are not supported; name the reactor and instantiate it in deployment".into(), span: None, label: None, help: None, severity: miette::Severity::Error });
            continue;
        };
        if reactor_names.insert(name.value, "reactor").is_some() {
            errors.push(ValidationError::at(
                format!("duplicate reactor `{}`", name.value),
                name.span,
            ));
        }
        let mut scope = Scope::new();
        if let Some(params) = &r.params {
            for p in &params.params {
                if scope
                    .insert(
                        p.name.value,
                        p.type_ref.as_ref().and_then(|t| supported_type(Some(t))),
                    )
                    .is_some()
                {
                    errors.push(ValidationError::at(
                        format!("duplicate parameter `{}`", p.name.value),
                        p.name.span,
                    ));
                }
                if p.type_ref.is_none() {
                    errors.push(ValidationError::at(
                        format!("parameter `{}` requires an explicit type", p.name.value),
                        p.name.span,
                    ));
                }
                check_type(p.type_ref.as_ref(), &p.name, &mut errors);
            }
            // Register every parameter before checking defaults, without using
            // the caller's scope or repeating diagnostics for each instance.
            for p in &params.params {
                if let Some(init) = &p.initializer {
                    initializer(init, &scope, &mut errors);
                    if p.type_ref.is_some() {
                        typed_initializer(init, p.type_ref.as_ref(), &scope, &mut errors);
                    }
                    if let Expression::ParamRef(reference) = &init.expr {
                        if let Some(expected) =
                            p.type_ref.as_ref().and_then(|t| supported_type(Some(t)))
                        {
                            if scope.get(reference.name.value).and_then(Option::as_ref)
                                == Some(&expected)
                            {
                                errors.push(ValidationError::at(
                                format!("default parameter `{}` references `{}`; dependent default evaluation is not supported", p.name.value, reference.name.value),
                                reference.name.span,
                            ).help("use a constant default; dependent defaults require frontend name resolution and evaluation"));
                            }
                        }
                    }
                }
            }
        }
        // Ports become block arguments before body operations are emitted.
        for b in &r.body {
            match b {
                ReactorBodyItem::InputPort(p) => {
                    if scope
                        .insert(
                            p.name.value,
                            supported_type(p.type_ref.as_ref())
                                .map(|t| format!("!rflow.input<{t}>")),
                        )
                        .is_some()
                    {
                        errors.push(ValidationError::at(
                            format!("duplicate declaration `{}`", p.name.value),
                            p.name.span,
                        ));
                    }
                    width(p.width.as_ref(), &p.name, &mut errors);
                    check_type(p.type_ref.as_ref(), &p.name, &mut errors);
                }
                ReactorBodyItem::OutputPort(p) => {
                    if scope
                        .insert(
                            p.name.value,
                            supported_type(p.type_ref.as_ref())
                                .map(|t| format!("!rflow.output<{t}>")),
                        )
                        .is_some()
                    {
                        errors.push(ValidationError::at(
                            format!("duplicate declaration `{}`", p.name.value),
                            p.name.span,
                        ));
                    }
                    width(p.width.as_ref(), &p.name, &mut errors);
                    check_type(p.type_ref.as_ref(), &p.name, &mut errors);
                }
                _ => {}
            }
        }
        let mut instances = BTreeMap::new();
        // Reaction symbols are separate from SSA value names (e.g. states).
        let mut reaction_names = BTreeMap::new();
        for b in &r.body {
            let declared = match b {
                ReactorBodyItem::StateVar(s) => {
                    s.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    Some((
                        &s.name,
                        supported_type(s.type_ref.as_ref()).filter(|t| t != "none"),
                    ))
                }
                ReactorBodyItem::Timer(t) => {
                    t.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    Some((&t.name, Some("!rflow.timer".into())))
                }
                ReactorBodyItem::Action(a) => {
                    a.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    Some((
                        &a.name,
                        supported_type(a.type_ref.as_ref()).map(|_| "!rflow.action".into()),
                    ))
                }
                ReactorBodyItem::Instantiation(i) => {
                    i.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    instances.insert(i.instance.value, i);
                    Some((&i.instance, Some("!rflow.instance".into())))
                }
                ReactorBodyItem::Connection(c) => {
                    c.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    None
                }
                ReactorBodyItem::Reaction(reaction) => {
                    if let Some(reaction_name) = &reaction.name {
                        if reaction_names
                            .insert(reaction_name.value, reaction_name.span)
                            .is_some()
                        {
                            errors.push(
                                ValidationError::at(
                                    format!(
                                        "duplicate reaction `{}` in reactor `{}`",
                                        reaction_name.value, name.value
                                    ),
                                    reaction_name.span,
                                )
                                .help("use a unique reaction name within this reactor; different reactors may reuse the same name"),
                            );
                        }
                    }
                    reaction.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    None
                }
                ReactorBodyItem::Preamble(preamble) => {
                    errors.push(
                        ValidationError::at(
                            format!("reactor-local preamble in `{}` is not supported", name.value),
                            preamble.code.body.span,
                        )
                        .help("reactor-local preamble emission is not implemented; compilation stops so the code is not silently discarded"),
                    );
                    None
                }
                ReactorBodyItem::Method(_) | ReactorBodyItem::Init(_) => {
                    errors.push(ValidationError::at(
                        "method/init emission is not implemented",
                        name.span,
                    ));
                    None
                }
                _ => None,
            };
            if let Some((id, value_type)) = declared {
                if scope.insert(id.value, value_type).is_some() {
                    errors.push(ValidationError::at(
                        format!("duplicate declaration `{}`", id.value),
                        id.span,
                    ));
                }
            }
        }
    }
    if let Some(d) = &model.deployment {
        let mut instances = BTreeMap::new();
        let scope = Scope::new();
        for b in &d.body {
            match b {
                DeploymentBodyItem::Instantiation(i) => {
                    i.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: None,
                        },
                        &mut errors,
                    );
                    if instances.insert(i.instance.value, i).is_some() {
                        errors.push(ValidationError::at(
                            format!("duplicate instance `{}`", i.instance.value),
                            i.instance.span,
                        ));
                    }
                }
                DeploymentBodyItem::Connection(c) => c.validate_for_emission(
                    &ValidationContext {
                        model,
                        instances: &instances,
                        scope: &scope,
                        reactor_name: None,
                    },
                    &mut errors,
                ),
            }
        }
    }
    errors
}
