//! Checks that require both lexical scope and the frontend's current capabilities.
use super::ast_validation::ValidationError;
use crate::ast::*;
use crate::ir::type_ref_to_mlir;
use std::collections::BTreeMap;

// Types match emitted SSA values, including wrappers for ports and actions.
// None preserves a declaration whose type is invalid, avoiding cascading errors.
type Scope<'a> = BTreeMap<&'a str, Option<String>>;

fn missing(
    id: &Identifier<'_>,
    kind: &str,
    names: impl Iterator<Item = String>,
) -> ValidationError {
    let names: Vec<_> = names.collect();
    let suggestion = names.iter().find(|candidate| {
        let a: Vec<_> = id.value.chars().collect();
        let b: Vec<_> = candidate.chars().collect();
        a.len() == b.len() && a.iter().zip(&b).filter(|(a, b)| a != b).count() == 1
    });
    let hint = suggestion
        .map(|s| format!("; did you mean `{s}`?"))
        .unwrap_or_default();
    ValidationError::at(format!("{kind} `{}` not found", id.value), id.span)
        .help(format!("available {kind}s: {}{hint}", names.join(", ")))
}

fn width(w: Option<&WidthSpec<'_>>, id: &Identifier<'_>, errors: &mut Vec<ValidationError>) {
    if let Some(w) = w {
        if !matches!(w.terms.as_slice(), [WidthTerm::Integer(n)] if n.value > 0 && n.value <= i64::MAX as u64)
        {
            errors.push(ValidationError::at(format!("unsupported width for `{}`", id.value), id.span)
                .help("use a single positive integer width; inferred and computed widths are not implemented"));
        }
    }
}

fn ty(t: Option<&TypeRef<'_>>) -> String {
    match t {
        None => "i64".into(),
        Some(TypeRef::Time(_)) => "i64".into(),
        Some(TypeRef::Code(c)) => c.body.as_str().trim().into(),
        Some(TypeRef::Generic(g)) => g
            .name
            .parts
            .iter()
            .map(|p| p.value)
            .collect::<Vec<_>>()
            .join("."),
    }
}

fn supported_type(t: Option<&TypeRef<'_>>) -> Option<String> {
    if matches!(t, Some(TypeRef::Generic(g)) if !g.pointers.is_empty() || g.array_spec.is_some() || !g.type_args.is_empty())
    {
        return None;
    }
    let mapped = type_ref_to_mlir(t);
    ["i1", "i8", "i32", "i64", "f32", "f64", "none"]
        .contains(&mapped.as_str())
        .then_some(mapped)
}

fn check_type(
    t: Option<&TypeRef<'_>>,
    id: &Identifier<'_>,
    errors: &mut Vec<ValidationError>,
) -> bool {
    if let Some(TypeRef::Generic(g)) = t {
        if let Some(pointer) = g.pointers.first() {
            errors.push(
                ValidationError::at(
                    format!("pointer type for `{}` is not supported", id.value),
                    pointer.span,
                )
                .help("pointer types are not implemented by frontend emission; use a supported non-pointer type only if it preserves the intended semantics"),
            );
            return false;
        }
    }
    // Validate the type text emission will actually parse. Code types bypass
    // LF alias mapping, so e.g. {=int=} must not pass just because int does.
    if supported_type(t).is_none() {
        if let Some(TypeRef::Code(code)) = t {
            errors.push(
                ValidationError::at(
                    format!("unsupported code type for `{}`: `{}`", id.value, ty(t)),
                    code.body.span,
                )
                .help("code types are passed directly to MLIR; use a supported MLIR type (i1, i8, i32, i64, f32, f64, none), or write an LF type such as int or bool without {= =}"),
            );
            return false;
        }
        errors.push(
            ValidationError::at(
                format!("unsupported type for `{}`: {}", id.value, ty(t)),
                id.span,
            )
            .help("array, generic and custom types are not yet supported by frontend emission"),
        );
        return false;
    }
    true
}

fn initializer(i: &Initializer<'_>, scope: &Scope<'_>, errors: &mut Vec<ValidationError>) {
    match &i.expr {
        Expression::ParamRef(p) if !scope.contains_key(p.name.value) => {
            errors.push(missing(
                &p.name,
                "value",
                scope.keys().map(|s| s.to_string()),
            ));
        }
        Expression::Code(c) if c.code.body.as_str().trim().parse::<i64>().is_err() => {
            errors.push(
                ValidationError::at("unsupported C expression initializer", i.span)
                    .help("only integer constants such as {=42=} are currently supported"),
            );
        }
        Expression::Time(_)
        | Expression::Literal(LiteralExpr {
            literal: Literal::Str(_) | Literal::Char(_),
            ..
        }) => {
            errors.push(ValidationError::at(
                "unsupported initializer in frontend emission",
                i.span,
            ));
        }
        _ => {}
    }
}

fn typed_initializer(
    i: &Initializer<'_>,
    t: Option<&TypeRef<'_>>,
    scope: &Scope<'_>,
    errors: &mut Vec<ValidationError>,
) {
    let Some(expected) = supported_type(t) else {
        return;
    };
    if let Expression::ParamRef(p) = &i.expr {
        if let Some(Some(actual)) = scope.get(p.name.value) {
            if actual != &expected {
                errors.push(ValidationError::at(
                    format!("initializer reference `{}` has type `{actual}`, but expected `{expected}`", p.name.value),
                    p.name.span,
                ).help("use a value with the expected type; implicit conversions and reading port/action payloads are not implemented here"));
            }
        }
        return;
    }
    let t = ty(t);
    let integer_bits = match t.as_str() {
        "bool" | "i1" => Some(1),
        "char" | "i8" => Some(8),
        "int" | "i32" | "int32_t" | "uint32_t" | "u32" => Some(32),
        "i64" | "long" | "size_t" | "int64_t" | "uint64_t" | "u64" => Some(64),
        _ => None,
    };
    let number = match &i.expr {
        Expression::Literal(LiteralExpr {
            literal: Literal::Int(n),
        }) => Some(n.value),
        Expression::Code(c) => c.code.body.as_str().trim().parse::<i64>().ok(),
        _ => None,
    };
    let invalid = if let Some(n) = number {
        let unsigned = matches!(
            t.as_str(),
            "u32" | "uint32_t" | "u64" | "uint64_t" | "size_t"
        );
        match integer_bits {
            Some(1) => !(0..=1).contains(&n),
            Some(bits) if unsigned => n < 0 || i128::from(n) >= (1i128 << bits),
            Some(bits) if bits < 64 => n < -(1i64 << (bits - 1)) || n >= (1i64 << (bits - 1)),
            Some(_) => false,
            None => true,
        }
    } else {
        match &i.expr {
            Expression::Literal(LiteralExpr {
                literal: Literal::Bool(_),
            }) => integer_bits != Some(1),
            Expression::Literal(LiteralExpr {
                literal: Literal::Float(_),
            }) => !matches!(t.as_str(), "double" | "f64"),
            _ => false,
        }
    };
    if invalid {
        errors.push(ValidationError::at(format!("initializer cannot be emitted with declared type `{t}`"), i.span)
            .help("use a value representable by the declared type; implicit numeric conversions are not implemented"));
    }
}

fn time(e: &Expression<'_>, span: pest::Span<'_>, errors: &mut Vec<ValidationError>) {
    let value = match e {
        Expression::Literal(LiteralExpr {
            literal: Literal::Int(i),
        }) => Some(i.value as i128),
        Expression::Time(TimeVal::Duration(d)) => {
            let factor: i128 = match d.unit.name.value {
                "ns" | "nsec" => 1,
                "us" | "usec" => 1000,
                "ms" | "msec" => 1_000_000,
                "s" | "sec" => 1_000_000_000,
                "min" => 60_000_000_000,
                "h" | "hour" => 3_600_000_000_000,
                "d" | "day" => 86_400_000_000_000,
                "w" | "week" => 604_800_000_000_000,
                _ => {
                    errors.push(ValidationError::at(
                        format!("unknown time unit `{}`", d.unit.name.value),
                        d.unit.name.span,
                    ));
                    return;
                }
            };
            Some(i128::from(d.value.value) * factor)
        }
        _ => None,
    };
    match value {
        Some(n) if (0..=i64::MAX as i128).contains(&n) => {}
        Some(_) => errors.push(ValidationError::at("time must fit in a non-negative i64 nanosecond value", span)),
        None => errors.push(ValidationError::at("unsupported time expression", span)
            .help("frontend time emission currently requires an integer literal or a duration such as 10 msec")),
    }
}

impl ValidateForEmission for Instantiation<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_>,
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
            if seen.insert(a.param.value, "parameter").is_some() {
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
            initializer(&a.initializer, scope, errors);
            if let Some(p) = params.iter().find(|p| p.name.value == a.param.value) {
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

fn reference<'a>(
    v: &'a VarRef<'a>,
    scope: &Scope<'_>,
    instances: &BTreeMap<&str, &'a Instantiation<'a>>,
    model: &'a Model<'a>,
    is_effect: bool,
    errors: &mut Vec<ValidationError>,
) {
    match v {
        VarRef::Simple(s) => {
            if !scope.contains_key(s.name.value) {
                errors.push(missing(
                    &s.name,
                    "reaction reference",
                    scope.keys().map(|s| s.to_string()),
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
            let Some(inst) = instances.get(d.container.value) else {
                errors.push(missing(
                    &d.container,
                    "reactor instance",
                    instances.keys().map(|s| s.to_string()),
                ));
                return;
            };
            let Some(r) = model
                .reactors
                .iter()
                .find(|r| r.name.as_ref().is_some_and(|n| n.value == inst.reactor.value))
            else {
                return;
            };
            // sources/observers reference child outputs; effects reference child inputs
            let ports: Vec<&str> = r
                .body
                .iter()
                .filter_map(|b| match b {
                    ReactorBodyItem::OutputPort(p) if !is_effect => Some(p.name.value),
                    ReactorBodyItem::InputPort(p) if is_effect => Some(p.name.value),
                    _ => None,
                })
                .collect();
            if !ports.contains(&d.variable.value) {
                let kind = if is_effect { "input port" } else { "output port" };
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

impl ValidateForEmission for Timer<'_> {
    fn validate_for_emission(
        &self,
        _context: &ValidationContext<'_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        for e in [&self.offset, &self.period] {
            if let Some(e) = e {
                time(e, self.name.span, errors);
            }
        }
    }
}

impl ValidateForEmission for Action<'_> {
    fn validate_for_emission(
        &self,
        _context: &ValidationContext<'_, '_>,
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
        context: &ValidationContext<'_, '_>,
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
            initializer(i, context.scope, errors);
            if !is_none {
                typed_initializer(i, self.type_ref.as_ref(), context.scope, errors);
            }
        }
    }
}

impl ValidateForEmission for Reaction<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        for source in &self.sources {
            match source {
                TriggerRef::Var(v) => {
                    reference(v, context.scope, context.instances, context.model, false, errors)
                }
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
            reference(v, context.scope, context.instances, context.model, false, errors);
        }
        for v in self.effects.iter().flat_map(|e| &e.value) {
            reference(v, context.scope, context.instances, context.model, true, errors);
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

impl ValidateForEmission for Connection<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        let instances = context.instances;
        let model = context.model;
        let mut endpoints = Vec::new();
        let mut endpoint_types = Vec::new();
        if let Some(after) = &self.after {
            time(&after.expression, after.span, errors);
        }
        for (refs, is_child_output_side) in [(&self.lhs.ports, true), (&self.rhs, false)] {
            for v in refs {
                if let VarRef::Simple(s) = v {
                    // Parent-port forwarding: `in -> x.in` or `x.out -> out`.
                    // Only valid inside a reactor body, not in deployment.
                    let Some(reactor) = context.reactor_name.and_then(|name| {
                        model.reactors.iter().find(|r| r.name.as_ref().is_some_and(|n| n.value == name.value))
                    }) else {
                        errors.push(
                            ValidationError::at("unsupported connection endpoint", s.name.span)
                                .help("simple port references are only valid inside reactors, not in deployments"),
                        );
                        continue;
                    };
                    if refs.len() != 1 || self.lhs.iterated.is_some() || s.alias.is_some() {
                        errors.push(ValidationError::at("unsupported connection form", s.name.span));
                    }
                    // LHS (is_child_output_side=true) → must be a parent input port
                    // RHS (is_child_output_side=false) → must be a parent output port
                    let is_parent_input = is_child_output_side;
                    let ports: Vec<&str> = reactor
                        .body
                        .iter()
                        .filter_map(|b| match b {
                            ReactorBodyItem::InputPort(p) if is_parent_input => Some(p.name.value),
                            ReactorBodyItem::OutputPort(p) if !is_parent_input => Some(p.name.value),
                            _ => None,
                        })
                        .collect();
                    if !ports.contains(&s.name.value) {
                        let kind = if is_parent_input { "input port" } else { "output port" };
                        errors.push(missing(&s.name, kind, ports.iter().map(|s| s.to_string())));
                    }
                    continue;
                }
                if let VarRef::Interleaved(i) = v {
                    errors.push(ValidationError::at(
                        "interleaved connection references are not supported",
                        i.variable.span,
                    ));
                    continue;
                }
                let VarRef::Dotted(d) = v else { unreachable!() };
                let output = is_child_output_side;
                if refs.len() != 1
                    || self.lhs.iterated.is_some()
                    || d.alias.is_some()
                    || self.physical_port.is_some()
                {
                    errors.push(ValidationError::at("unsupported connection form", d.container.span)
                    .help("frontend emission currently supports one logical instance output connected to one instance input"));
                }
                let Some(i) = instances.get(d.container.value) else {
                    errors.push(missing(
                        &d.container,
                        "reactor instance",
                        instances.keys().map(|s| s.to_string()),
                    ));
                    continue;
                };
                let Some(r) = model
                    .reactors
                    .iter()
                    .find(|r| r.name.as_ref().is_some_and(|n| n.value == i.reactor.value))
                else {
                    continue;
                };
                let ports: Vec<_> = r
                    .body
                    .iter()
                    .filter_map(|b| match b {
                        ReactorBodyItem::OutputPort(p) if output => Some(p.name.value),
                        ReactorBodyItem::InputPort(p) if !output => Some(p.name.value),
                        _ => None,
                    })
                    .collect();
                if !ports.contains(&d.variable.value) {
                    errors.push(missing(
                        &d.variable,
                        if output { "output port" } else { "input port" },
                        ports.iter().map(|s| s.to_string()),
                    ));
                } else if refs.len() == 1 {
                    let port = r.body.iter().find_map(|b| match b {
                        ReactorBodyItem::OutputPort(p)
                            if output && p.name.value == d.variable.value =>
                        {
                            Some((p.width.as_ref(), supported_type(p.type_ref.as_ref())))
                        }
                        ReactorBodyItem::InputPort(p)
                            if !output && p.name.value == d.variable.value =>
                        {
                            Some((p.width.as_ref(), supported_type(p.type_ref.as_ref())))
                        }
                        _ => None,
                    });
                    let Some((port_width, payload_type)) = port else {
                        continue;
                    };
                    endpoint_types.push((d, payload_type));
                    let fixed_width = |w: Option<&WidthSpec<'_>>| match w {
                        None => Some(1),
                        Some(w) => match w.terms.as_slice() {
                            [WidthTerm::Integer(n)]
                                if n.value > 0 && n.value <= i64::MAX as u64 =>
                            {
                                Some(n.value)
                            }
                            _ => None,
                        },
                    };
                    // Emission can expand a bank or a multiport, but not both together.
                    if i.width.is_some() && port_width.is_some() {
                        errors.push(ValidationError::at(
                        format!("unsupported connection endpoint `{}.{}`: multiport on a reactor bank", d.container.value, d.variable.value),
                        d.variable.span,
                    ).help("connecting a bank's multiport is not implemented; use a scalar port on a bank or a multiport on a single instance"));
                    } else if let (Some(bank), Some(port)) =
                        (fixed_width(i.width.as_ref()), fixed_width(port_width))
                    {
                        endpoints.push((d, bank * port));
                    }
                }
            }
        }
        if let [(source, Some(source_type)), (destination, Some(destination_type))] =
            endpoint_types.as_slice()
        {
            if source_type != destination_type {
                errors.push(ValidationError::at(
                format!("connection type mismatch: `{}.{}` has payload type `{}`, but `{}.{}` has payload type `{}`",
                    source.container.value, source.variable.value, source_type,
                    destination.container.value, destination.variable.value, destination_type),
                destination.variable.span,
            ).help("connect ports with matching payload types; implicit conversions between connected ports are not supported"));
            }
        }
        if let [(source, source_width), (destination, destination_width)] = endpoints.as_slice() {
            if source_width != destination_width {
                errors.push(ValidationError::at(
                format!("unsupported connection width mismatch: `{}.{}` has width {}, but `{}.{}` has width {}",
                    source.container.value, source.variable.value, source_width,
                    destination.container.value, destination.variable.value, destination_width),
                destination.variable.span,
            ).help("frontend emission currently requires equal endpoint widths; implicit expansion or truncation is not implemented"));
            }
        }
    }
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
