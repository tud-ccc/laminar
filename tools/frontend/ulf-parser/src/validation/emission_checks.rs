//! Checks that require both lexical scope and the frontend's current capabilities.
use super::ast_validation::ValidationError;
use crate::ast::*;
use crate::elaboration::{BodyItem, EffectiveInstance, ElaboratedModel};
use crate::ir::type_ref_to_mlir;
use std::collections::BTreeMap;

/// Declaration identity is independent of its payload type. Even an invalid
/// type retains its kind so role errors can be checked without guessing types.
#[derive(Clone, Copy)]
enum DeclarationKind {
    Parameter,
    State,
    Input,
    Output,
    Timer,
    Action,
    Instance,
}

impl DeclarationKind {
    fn description(self) -> &'static str {
        match self {
            Self::Parameter => "parameter",
            Self::State => "state variable",
            Self::Input => "input port",
            Self::Output => "output port",
            Self::Timer => "timer",
            Self::Action => "action",
            Self::Instance => "reactor instance",
        }
    }
}

struct ScopeValue {
    kind: DeclarationKind,
    // Matches emitted SSA types, including port/action wrappers. None keeps an
    // invalid declaration visible without cascading initializer type errors.
    ty: Option<String>,
}

type Scope<'a> = BTreeMap<&'a str, ScopeValue>;

mod checks;
mod connection;
mod expanded_connection;
mod nodes;

use checks::{check_type, initializer, supported_type, typed_initializer, width};

/// Read-only model, instances and values visible at the current validation position.
struct ValidationContext<'scope, 'view, 'ast> {
    model: &'ast Model<'ast>,
    instances: &'scope BTreeMap<&'view str, EffectiveInstance<'view, 'ast, 'ast>>,
    scope: &'scope Scope<'view>,
    reactor_name: Option<&'ast Identifier<'ast>>,
}

/// Collects emission diagnostics without changing the AST or stopping at the first error.
trait ValidateForEmission {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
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
        if reactor_names.insert(&*name.value, "reactor").is_some() {
            errors.push(ValidationError::at(
                format!("duplicate reactor `{}`", name.value),
                name.span,
            ));
        }
        let mut scope = Scope::new();
        if let Some(params) = &r.params {
            for p in &params.params {
                if register_parameter(&mut scope, p) {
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
                        if let Some(expected) = parameter_type(p) {
                            if scope
                                .get(&*reference.name.value)
                                .and_then(|value| value.ty.as_ref())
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
                    if register_value(&mut scope, &*p.name.value, body_declaration(b).unwrap().1) {
                        errors.push(ValidationError::at(
                            format!("duplicate declaration `{}`", p.name.value),
                            p.name.span,
                        ));
                    }
                    width(p.width.as_ref(), &p.name, &mut errors);
                    check_type(p.type_ref.as_ref(), &p.name, &mut errors);
                }
                ReactorBodyItem::OutputPort(p) => {
                    if register_value(&mut scope, &*p.name.value, body_declaration(b).unwrap().1) {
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
                    body_declaration(b)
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
                    body_declaration(b)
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
                    body_declaration(b)
                }
                ReactorBodyItem::Instantiation(i) => {
                    let instance = EffectiveInstance::from_source(i);
                    instance.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    instances.insert(instance.name, instance);
                    body_declaration(b)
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
                            .insert(&*reaction_name.value, reaction_name.span)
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
                if register_value(&mut scope, &*id.value, value_type) {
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
                    let instance = EffectiveInstance::from_source(i);
                    instance.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: None,
                        },
                        &mut errors,
                    );
                    if instances.insert(instance.name, instance).is_some() {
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

fn parameter_type(p: &Parameter<'_>) -> Option<String> {
    p.type_ref.as_ref().and_then(|t| supported_type(Some(t)))
}

/// Declarations use the same type and namespace rules in both scope walks.
fn body_declaration<'a, 'src>(
    item: &'a ReactorBodyItem<'src>,
) -> Option<(&'a Identifier<'src>, ScopeValue)> {
    let (id, kind, ty) = match item {
        ReactorBodyItem::InputPort(p) => (
            &p.name,
            DeclarationKind::Input,
            supported_type(p.type_ref.as_ref()).map(|t| format!("!rflow.input<{t}>")),
        ),
        ReactorBodyItem::OutputPort(p) => (
            &p.name,
            DeclarationKind::Output,
            supported_type(p.type_ref.as_ref()).map(|t| format!("!rflow.output<{t}>")),
        ),
        ReactorBodyItem::StateVar(s) => (
            &s.name,
            DeclarationKind::State,
            supported_type(s.type_ref.as_ref()).filter(|t| t != "none"),
        ),
        ReactorBodyItem::Timer(t) => (&t.name, DeclarationKind::Timer, Some("!rflow.timer".into())),
        ReactorBodyItem::Action(a) => (
            &a.name,
            DeclarationKind::Action,
            supported_type(a.type_ref.as_ref()).map(|_| "!rflow.action".into()),
        ),
        ReactorBodyItem::Instantiation(i) => (
            &i.instance,
            DeclarationKind::Instance,
            Some("!rflow.instance".into()),
        ),
        // Reaction symbols are separate from lexical values.
        _ => return None,
    };
    Some((id, ScopeValue { kind, ty }))
}

/// Revalidate generated instances only. The source model must already have
/// passed source validation; this is not a replacement for validate(Model).
pub fn validate_elaborated(expanded: &ElaboratedModel<'_, '_>) -> Vec<ValidationError> {
    // elaborate() preserves reactor order and returns Err for the entire model
    // if any scope fails, so successful plans correspond one-to-one to sources.
    debug_assert_eq!(expanded.reactors.len(), expanded.source.reactors.len());
    let mut errors = Vec::new();
    for (index, body) in expanded.reactors.iter().enumerate() {
        let Some(reactor) = expanded.source.reactors.get(index) else {
            continue;
        };
        let mut scope = Scope::new();
        for p in reactor.params.iter().flat_map(|p| &p.params) {
            register_parameter(&mut scope, p);
        }
        for item in &reactor.body {
            if matches!(
                item,
                ReactorBodyItem::InputPort(_) | ReactorBodyItem::OutputPort(_)
            ) {
                if let Some((id, ty)) = body_declaration(item) {
                    register_value(&mut scope, &*id.value, ty);
                }
            }
        }
        validate_expanded_scope(
            expanded.source,
            body,
            reactor.name.as_ref(),
            scope,
            &mut errors,
        );
    }
    if let Some(body) = &expanded.deployment {
        validate_expanded_scope(expanded.source, body, None, Scope::new(), &mut errors);
    }
    errors
}

fn validate_expanded_scope<'a>(
    model: &'a Model<'a>,
    body: &'a crate::elaboration::Scope<'a, 'a>,
    reactor_name: Option<&'a Identifier<'a>>,
    mut scope: Scope<'a>,
    errors: &mut Vec<ValidationError>,
) {
    let sources: Vec<_> = if let Some(name) = reactor_name {
        model
            .reactors
            .iter()
            .find(|r| r.name.as_ref().is_some_and(|n| n.value == name.value))
            .into_iter()
            .flat_map(|r| &r.body)
            .filter_map(|b| match b {
                ReactorBodyItem::Connection(c) => Some(c),
                _ => None,
            })
            .collect()
    } else {
        model
            .deployment
            .iter()
            .flat_map(|d| &d.body)
            .filter_map(|b| match b {
                DeploymentBodyItem::Connection(c) => Some(c),
                _ => None,
            })
            .collect()
    };
    expanded_connection::validate_groups(model, body, &sources, errors);
    let mut instances = BTreeMap::new();
    for item in &body.body {
        match item {
            BodyItem::Instance(instance) => {
                let view = instance.effective();
                let start = errors.len();
                view.validate_for_emission(
                    &ValidationContext {
                        model,
                        instances: &instances,
                        scope: &scope,
                        reactor_name,
                    },
                    errors,
                );
                for error in &mut errors[start..] {
                    error.message = format!(
                        "elaboration produced invalid instance `{}`: {}",
                        view.name, error.message
                    );
                }
                let name = view.name;
                let span = view.source.instance.span;
                let duplicate = if reactor_name.is_some() {
                    register_value(
                        &mut scope,
                        name,
                        ScopeValue {
                            kind: DeclarationKind::Instance,
                            ty: Some("!rflow.instance".into()),
                        },
                    )
                } else {
                    instances.contains_key(name)
                };
                if duplicate {
                    let earlier = instances.get(name).filter(|i| i.member.is_some());
                    let bank = earlier.unwrap_or(&view);
                    errors.push(match bank.member {
                        Some(_) => bank_member_clash(name, bank.source, span),
                        None => ValidationError::at(
                            format!(
                                "elaboration produced duplicate {} `{name}`",
                                if reactor_name.is_some() {
                                    "declaration"
                                } else {
                                    "instance"
                                }
                            ),
                            span,
                        ),
                    });
                }
                instances.insert(name, view);
            }
            BodyItem::Original(original) => {
                // Ports are registered up front; unchanged nodes are not revalidated.
                if matches!(
                    original,
                    ReactorBodyItem::InputPort(_) | ReactorBodyItem::OutputPort(_)
                ) {
                    continue;
                }
                if let Some((id, ty)) = body_declaration(original) {
                    if register_value(&mut scope, &*id.value, ty) {
                        errors.push(match instances.get(&*id.value) {
                            Some(i) if i.member.is_some() => {
                                bank_member_clash(&*id.value, i.source, i.source.instance.span)
                            }
                            other => ValidationError::at(
                                format!(
                                    "elaboration produced duplicate declaration `{}`",
                                    id.value
                                ),
                                other.map_or(id.span, |i| i.source.instance.span),
                            ),
                        });
                    }
                }
            }
            BodyItem::Connection { .. } | BodyItem::Channel(_) => {
                item.connection().unwrap().validate_for_emission(
                    &ValidationContext {
                        model,
                        instances: &instances,
                        scope: &scope,
                        reactor_name,
                    },
                    errors,
                );
            }
        }
    }
}

/// A generated bank member name is already declared in the same scope.
fn bank_member_clash(
    name: &str,
    bank: &Instantiation<'_>,
    span: pest::Span<'_>,
) -> ValidationError {
    ValidationError::at(
        format!(
            "bank `{}` generates member `{name}`, which is already declared",
            bank.instance.value
        ),
        span,
    )
    .help(format!(
        "rename the bank `{}` or the other declaration `{name}`",
        bank.instance.value
    ))
}

fn register_value<'a>(scope: &mut Scope<'a>, name: &'a str, value: ScopeValue) -> bool {
    scope.insert(name, value).is_some()
}

fn register_parameter<'a>(scope: &mut Scope<'a>, p: &'a Parameter<'a>) -> bool {
    register_value(
        scope,
        &*p.name.value,
        ScopeValue {
            kind: DeclarationKind::Parameter,
            ty: parameter_type(p),
        },
    )
}
