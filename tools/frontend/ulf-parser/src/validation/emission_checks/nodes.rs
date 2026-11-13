//! Validation implementations for non-connection AST nodes.
use super::{
    checks::*, DeclarationKind, Scope, ValidateForEmission, ValidationContext, ValidationError,
};
use crate::{ast::*, ir::type_ref_to_mlir};
use std::collections::BTreeMap;

impl ValidateForEmission for Instantiation<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        let i = self;
        let model = context.model;
        let scope = context.scope;
        width(i.width.as_ref(), &i.instance, errors);
        let target = model
            .reactors
            .iter()
            .find(|r| r.name.as_ref().is_some_and(|n| n.value == i.reactor.value));
        let Some(target) = target else {
            errors.push(missing(
                &i.reactor,
                "reactor",
                model
                    .reactors
                    .iter()
                    .filter_map(|r| r.name.as_ref().map(|n| n.value.to_string())),
            ));
            return;
        };
        if i.constructor.value != i.reactor.value {
            errors.push(ValidationError::at(
                format!(
                    "constructor `{}` does not match reactor `{}`",
                    i.constructor.value, i.reactor.value
                ),
                i.constructor.span,
            ));
        }
        let params = target
            .params
            .as_ref()
            .map(|p| p.params.as_slice())
            .unwrap_or_default();
        let mut seen = BTreeMap::new();
        for a in &i.assignments {
            if seen.insert(&*a.param.value, "parameter").is_some() {
                errors.push(ValidationError::at(
                    format!("duplicate parameter assignment `{}`", a.param.value),
                    a.param.span,
                ));
            }
            if !params.iter().any(|p| p.name.value == a.param.value) {
                errors.push(missing(
                    &a.param,
                    "parameter",
                    params.iter().map(|p| p.name.value.to_string()),
                ));
            }
            let declared = params.iter().find(|p| p.name.value == a.param.value);
            let declared_type = declared.and_then(|p| p.type_ref.as_ref());
            initializer(&a.initializer, declared_type, scope, errors);
            if let Some(p) = declared {
                if p.type_ref.is_some() {
                    typed_initializer(&a.initializer, p.type_ref.as_ref(), scope, errors);
                }
            }
        }
        for p in params {
            // Default expressions are checked once in the target reactor's scope.
            if !i.assignments.iter().any(|a| a.param.value == p.name.value)
                && p.initializer.is_none()
            {
                errors.push(ValidationError::at(
                    format!(
                        "instance `{}` is missing required parameter `{}`",
                        i.instance.value, p.name.value
                    ),
                    i.instance.span,
                ));
            }
        }
    }
}

/// Reaction reference positions, named after `Reaction::sources`, `observers`
/// and `effects`. Sources and observers currently accept the same declarations.
#[derive(Clone, Copy)]
enum ReferenceRole {
    Source,
    Observer,
    Effect,
}

impl ReferenceRole {
    fn name(self) -> &'static str {
        match self {
            Self::Source => "source",
            Self::Observer => "observer",
            Self::Effect => "effect",
        }
    }
    fn allows(self, kind: DeclarationKind) -> bool {
        match self {
            Self::Source | Self::Observer => matches!(
                kind,
                DeclarationKind::Input | DeclarationKind::Action | DeclarationKind::Timer
            ),
            Self::Effect => matches!(kind, DeclarationKind::Output | DeclarationKind::Action),
        }
    }
    fn help(self, kind: DeclarationKind) -> &'static str {
        match kind {
            DeclarationKind::State | DeclarationKind::Parameter => "read parameters and state in the reaction body; they are not reaction sources, observers or effects",
            DeclarationKind::Instance => match self {
                Self::Effect => "name an input port of the child, such as child.inp, instead of the whole instance",
                _ => "name an output port of the child, such as child.out, instead of the whole instance",
            },
            _ => match self {
                Self::Source => "use a local input, action or timer, a child output, or startup/shutdown",
                Self::Observer => "use a local input, action or timer, or an output port of a child instance",
                Self::Effect => "use a local output or action, or an input port of a child instance",
            },
        }
    }
}

fn reference<'a>(
    v: &'a VarRef<'a>,
    scope: &Scope<'_>,
    instances: &BTreeMap<&str, &'a Instantiation<'a>>,
    model: &'a Model<'a>,
    role: ReferenceRole,
    errors: &mut Vec<ValidationError>,
) {
    let container = match v {
        VarRef::Simple(s) => Some(&s.name),
        VarRef::Dotted(d) => Some(&d.container),
        VarRef::Interleaved(i) => i.container.as_ref(),
    };
    let is_bank =
        |id: &&Identifier<'_>| instances.get(&*id.value).is_some_and(|i| i.width.is_some());
    if let Some(id) = container.filter(is_bank) {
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
        return;
    }
    match v {
        VarRef::Simple(s) => {
            if let Some(value) = scope.get(&*s.name.value) {
                if !role.allows(value.kind) {
                    errors.push(
                        ValidationError::at(
                            format!(
                                "{} `{}` cannot be used as a reaction {}",
                                value.kind.description(),
                                s.name.value,
                                role.name()
                            ),
                            s.name.span,
                        )
                        .help(role.help(value.kind)),
                    );
                }
            } else {
                errors.push(missing(
                    &s.name,
                    "reaction reference",
                    scope
                        .iter()
                        .filter(|(_, value)| role.allows(value.kind))
                        .map(|(name, _)| name.to_string()),
                ));
            }
            if s.alias.is_some() {
                errors.push(ValidationError::at(
                    "reaction aliases are not supported by emission",
                    s.name.span,
                ));
            }
        }
        VarRef::Dotted(d) => {
            let Some(inst) = instances.get(&*d.container.value) else {
                errors.push(missing(
                    &d.container,
                    "reactor instance",
                    instances.keys().map(|s| s.to_string()),
                ));
                return;
            };
            let Some(r) = model.reactors.iter().find(|r| {
                r.name
                    .as_ref()
                    .is_some_and(|n| n.value == inst.reactor.value)
            }) else {
                return;
            };
            let is_effect = matches!(role, ReferenceRole::Effect);
            // Sources/observers reference child outputs; effects reference child inputs.
            let ports: Vec<&str> = r
                .body
                .iter()
                .filter_map(|b| match b {
                    ReactorBodyItem::OutputPort(p) if !is_effect => Some(&*p.name.value),
                    ReactorBodyItem::InputPort(p) if is_effect => Some(&*p.name.value),
                    _ => None,
                })
                .collect();
            if !ports.contains(&&*d.variable.value) {
                let kind = if is_effect {
                    "input port"
                } else {
                    "output port"
                };
                errors.push(missing(
                    &d.variable,
                    kind,
                    ports.iter().map(|s| s.to_string()),
                ));
            }
            if d.alias.is_some() {
                errors.push(ValidationError::at(
                    "nested port aliases are not supported by emission",
                    d.container.span,
                ));
            }
        }
        VarRef::Interleaved(i) => errors.push(ValidationError::at(
            "interleaved reaction references are not supported",
            i.variable.span,
        )),
    }
}

impl ValidateForEmission for Timer<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        // The reactor's `time` parameters, which a timer may use directly.
        let time_parameters: Vec<&str> = context
            .reactor_name
            .and_then(|name| context.model.reactor(&name.value))
            .and_then(|r| r.params.as_ref())
            .map(|ps| {
                ps.params
                    .iter()
                    .filter(|p| matches!(p.type_ref, Some(TypeRef::Time(_))))
                    .map(|p| &*p.name.value)
                    .collect()
            })
            .unwrap_or_default();
        for e in [&self.offset, &self.period].into_iter().flatten() {
            match e {
                Expression::ParamRef(p) if time_parameters.contains(&&*p.name.value) => {}
                Expression::ParamRef(p) => errors.push(
                    ValidationError::at(
                        format!(
                            "timer `{}` uses `{}`, which is not a `time` parameter",
                            self.name.value, p.name.value
                        ),
                        p.name.span,
                    )
                    .help(if time_parameters.is_empty() {
                        "declare a reactor parameter of type `time`".to_string()
                    } else {
                        format!("available time parameters: {}", time_parameters.join(", "))
                    }),
                ),
                _ => time(e, self.name.span, errors),
            }
        }
    }
}

impl ValidateForEmission for Action<'_> {
    fn validate_for_emission(
        &self,
        _context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        check_type(self.type_ref.as_ref(), &self.name, errors);
        for e in [&self.min_delay, &self.min_spacing].into_iter().flatten() {
            time(e, self.name.span, errors);
        }
        for annotation in &self.annotations {
            if annotation.name.value == "max_pending_events"
                && !matches!(annotation.params.as_slice(), [AttrParm { value: AttrParmValue::Literal(Literal::Int(n)), .. }] if n.value > 0)
            {
                errors.push(ValidationError::at(
                    "max_pending_events requires one positive integer",
                    annotation.name.span,
                ));
            }
        }
    }
}

impl ValidateForEmission for StateVar<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        let valid_type = check_type(self.type_ref.as_ref(), &self.name, errors);
        let is_none = valid_type && type_ref_to_mlir(self.type_ref.as_ref()) == "none";
        if is_none {
            errors.push(
                ValidationError::at(
                    format!("state `{}` cannot use type `none`", self.name.value),
                    self.name.span,
                )
                .help("frontend state variables require a supported value type such as int or bool; none is supported for payload-free ports and actions"),
            );
        }
        if let Some(i) = &self.initializer {
            initializer(i, self.type_ref.as_ref(), context.scope, errors);
            if !is_none {
                typed_initializer(i, self.type_ref.as_ref(), context.scope, errors);
            }
        }
    }
}

impl ValidateForEmission for Reaction<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        for source in &self.sources {
            match source {
                TriggerRef::Var(v) => reference(
                    v,
                    context.scope,
                    context.instances,
                    context.model,
                    ReferenceRole::Source,
                    errors,
                ),
                TriggerRef::Builtin(b) if b.trigger.span.as_str() == "reset" => {
                    errors.push(ValidationError::at(
                        "reset trigger is not supported by emission",
                        b.trigger.span,
                    ));
                }
                _ => {}
            }
        }
        for v in self.observers.iter().flat_map(|o| &o.value) {
            reference(
                v,
                context.scope,
                context.instances,
                context.model,
                ReferenceRole::Observer,
                errors,
            );
        }
        for v in self.effects.iter().flat_map(|e| &e.value) {
            reference(
                v,
                context.scope,
                context.instances,
                context.model,
                ReferenceRole::Effect,
                errors,
            );
        }
        if self.deadline.is_some() || self.tardy.is_some() {
            let message = "deadline/tardy emission is not implemented";
            let error = match context.reactor_name {
                Some(name) => ValidationError::at(message, name.span),
                None => ValidationError {
                    message: message.into(),
                    span: None,
                    label: None,
                    help: None,
                    severity: miette::Severity::Error,
                },
            };
            errors.push(error);
        }
    }
}
