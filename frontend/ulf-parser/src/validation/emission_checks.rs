//! Checks that require both lexical scope and the frontend's current capabilities.
use super::ast_validation::ValidationError;
use crate::ast::*;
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
    /// The bank whose member elaboration generated this name.
    bank: Option<String>,
}

type Scope<'a> = BTreeMap<&'a str, ScopeValue>;

mod checks;
mod connection;
mod nodes;

use checks::{check_type, initializer, supported_type, typed_initializer, width};

/// Read-only model, instances and values visible at the current validation position.
struct ValidationContext<'scope, 'view, 'ast> {
    model: &'ast Model<'ast>,
    instances: &'scope BTreeMap<&'view str, &'ast Instantiation<'ast>>,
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
                    initializer(init, p.type_ref.as_ref(), &scope, &mut errors);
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
        // Connections and reactions may refer to declarations that follow
        // them, as in LF, so they are checked once every declaration is
        // known. Initializers still only see what is declared before them.
        // Each entry remembers where its diagnostics belong in `errors`.
        let mut deferred = Vec::new();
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
                    i.validate_for_emission(
                        &ValidationContext {
                            model,
                            instances: &instances,
                            scope: &scope,
                            reactor_name: Some(name),
                        },
                        &mut errors,
                    );
                    instances.insert(&*i.instance.value, i);
                    body_declaration(b)
                }
                ReactorBodyItem::Connection(_) => {
                    deferred.push((errors.len(), b));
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
                    deferred.push((errors.len(), b));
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
                if let Some(previous) = scope.insert(&*id.value, value_type) {
                    errors.push(duplicate("declaration", id, previous.bank.as_deref()));
                }
            }
        }
        let context = ValidationContext {
            model,
            instances: &instances,
            scope: &scope,
            reactor_name: Some(name),
        };
        splice_deferred(&mut errors, deferred, |b, errors| match b {
            ReactorBodyItem::Connection(c) => c.validate_for_emission(&context, errors),
            ReactorBodyItem::Reaction(reaction) => reaction.validate_for_emission(&context, errors),
            _ => {}
        });
    }
    if let Some(d) = &model.deployment {
        let mut instances = BTreeMap::new();
        let scope = Scope::new();
        let mut deferred = Vec::new();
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
                    if let Some(previous) = instances.insert(&*i.instance.value, i) {
                        let bank = previous
                            .instance
                            .is_generated()
                            .then(|| previous.instance.span.as_str());
                        errors.push(duplicate("instance", &i.instance, bank));
                    }
                }
                DeploymentBodyItem::Connection(c) => deferred.push((errors.len(), c)),
            }
        }
        let context = ValidationContext {
            model,
            instances: &instances,
            scope: &scope,
            reactor_name: None,
        };
        splice_deferred(&mut errors, deferred, |c, errors| {
            c.validate_for_emission(&context, errors)
        });
    }
    errors
}

/// Checks the deferred items and inserts their diagnostics where the items
/// were met, so diagnostics stay in source order.
fn splice_deferred<T>(
    errors: &mut Vec<ValidationError>,
    deferred: Vec<(usize, T)>,
    mut check: impl FnMut(T, &mut Vec<ValidationError>),
) {
    let mut found = Vec::new();
    for (position, item) in deferred {
        let mut item_errors = Vec::new();
        check(item, &mut item_errors);
        found.push((position, item_errors));
    }
    // Insert from the back so earlier positions stay valid.
    for (position, item_errors) in found.into_iter().rev() {
        errors.splice(position..position, item_errors);
    }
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
    let bank = id.is_generated().then(|| id.span.as_str().to_owned());
    Some((id, ScopeValue { kind, ty, bank }))
}

/// A name declared twice in one scope. When either declaration is a bank
/// member generated by elaboration, the bank is named, since the user did not
/// write that name. `earlier_bank` is the bank of the first declaration.
fn duplicate(kind: &str, id: &Identifier<'_>, earlier_bank: Option<&str>) -> ValidationError {
    let bank = id.is_generated().then(|| id.span.as_str()).or(earlier_bank);
    if let Some(bank) = bank {
        return ValidationError::at(
            format!(
                "bank `{bank}` generates member `{}`, which is already declared",
                id.value
            ),
            id.span,
        )
        .help(format!(
            "rename the bank `{bank}` or the other declaration `{}`",
            id.value
        ));
    }
    ValidationError::at(format!("duplicate {kind} `{}`", id.value), id.span)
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
            bank: None,
        },
    )
}
