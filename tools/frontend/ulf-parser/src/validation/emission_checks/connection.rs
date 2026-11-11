//! Connection endpoint, payload and width validation.
use super::{
    checks::{fixed_width, missing, supported_type, time},
    ValidateForEmission, ValidationContext, ValidationError,
};
use crate::ast::*;

impl ValidateForEmission for Connection<'_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        let instances = context.instances;
        let model = context.model;
        let mut endpoints = Vec::new();
        let mut endpoint_types = Vec::new();
        let forwarding = matches!(
            (self.lhs.ports.as_slice(), self.rhs.as_slice()),
            ([VarRef::Simple(_)], [VarRef::Dotted(_)]) | ([VarRef::Dotted(_)], [VarRef::Simple(_)])
        );
        let mut forwarding_endpoints = Vec::new();
        if let Some(after) = &self.after {
            time(&after.expression, after.span, errors);
        }
        if context.reactor_name.is_some() {
            if let ([VarRef::Simple(source)], [VarRef::Simple(destination)]) =
                (self.lhs.ports.as_slice(), self.rhs.as_slice())
            {
                errors.push(
                    ValidationError::at(
                        format!(
                            "local-to-local connection `{} -> {}` is not supported",
                            source.name.value, destination.name.value
                        ),
                        destination.name.span,
                    )
                    .help("port forwarding currently requires a child instance port on one side"),
                );
            }
        }
        for (refs, is_child_output_side) in [(&self.lhs.ports, true), (&self.rhs, false)] {
            for v in refs {
                if let VarRef::Simple(s) = v {
                    // Parent-port forwarding: `in -> x.in` or `x.out -> out`.
                    // Only valid inside a reactor body, not in deployment.
                    let Some(reactor) = context.reactor_name.and_then(|name| {
                        model
                            .reactors
                            .iter()
                            .find(|r| r.name.as_ref().is_some_and(|n| n.value == name.value))
                    }) else {
                        errors.push(
                            ValidationError::at("unsupported connection endpoint", s.name.span)
                                .help("simple port references are only valid inside reactors, not in deployments"),
                        );
                        continue;
                    };
                    if refs.len() != 1 || self.lhs.iterated.is_some() || s.alias.is_some() {
                        errors.push(ValidationError::at(
                            "unsupported connection form",
                            s.name.span,
                        ));
                    }
                    // LHS (is_child_output_side=true) → must be a parent input port
                    // RHS (is_child_output_side=false) → must be a parent output port
                    let is_parent_input = is_child_output_side;
                    let ports: Vec<_> = reactor
                        .body
                        .iter()
                        .filter_map(|b| match b {
                            ReactorBodyItem::InputPort(p) if is_parent_input => {
                                Some((&p.name, p.width.as_ref(), p.type_ref.as_ref()))
                            }
                            ReactorBodyItem::OutputPort(p) if !is_parent_input => {
                                Some((&p.name, p.width.as_ref(), p.type_ref.as_ref()))
                            }
                            _ => None,
                        })
                        .collect();
                    if let Some((name, width, ty)) =
                        ports.iter().find(|(name, _, _)| name.value == s.name.value)
                    {
                        if forwarding {
                            forwarding_endpoints.push(ForwardingEndpoint {
                                name: name.value.to_string(),
                                span: s.name.span,
                                width: fixed_width(*width),
                                payload: supported_type(*ty),
                            });
                        }
                    } else {
                        let kind = if is_parent_input {
                            "input port"
                        } else {
                            "output port"
                        };
                        errors.push(missing(
                            &s.name,
                            kind,
                            ports.iter().map(|(name, _, _)| name.value.to_string()),
                        ));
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
                let Some(i) = instances.get(&*d.container.value) else {
                    errors.push(missing(
                        &d.container,
                        "reactor instance",
                        instances.keys().map(|s| s.to_string()),
                    ));
                    continue;
                };
                if !model.reactors.iter().any(|r| {
                    r.name
                        .as_ref()
                        .is_some_and(|n| n.value == i.source.reactor.value)
                }) {
                    continue;
                }
                let ports = i.ports(model, output);
                if let Some(port) = ports.iter().find(|p| p.name.value == d.variable.value) {
                    if refs.len() != 1 {
                        continue;
                    }
                    let port_width = port.width;
                    if forwarding {
                        forwarding_endpoints.push(ForwardingEndpoint {
                            name: format!("{}.{}", d.container.value, d.variable.value),
                            span: d.variable.span,
                            width: fixed_width(port_width),
                            payload: supported_type(port.type_ref),
                        });
                    }
                    endpoint_types.push((d, supported_type(port.type_ref)));
                    if let (Some(bank), Some(port)) =
                        (fixed_width(i.width), fixed_width(port_width))
                    {
                        endpoints.push((d, bank, port, i.width.is_some(), port_width.is_some()));
                    }
                } else {
                    errors.push(missing(
                        &d.variable,
                        if output { "output port" } else { "input port" },
                        ports.iter().map(|p| p.name.value.to_string()),
                    ));
                }
            }
        }
        if let [source, destination] = forwarding_endpoints.as_slice() {
            validate_forwarding_shapes(source, destination, errors);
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
        if let [(source, source_bank, source_port, source_is_bank, source_multi), (destination, dest_bank, dest_port, dest_is_bank, dest_multi)] =
            endpoints.as_slice()
        {
            // Equal total channel counts do not permit crossing bank members.
            if *source_is_bank && *dest_is_bank && (*source_multi || *dest_multi) {
                if source_bank != dest_bank || source_port != dest_port {
                    errors.push(ValidationError::at(
                        format!("bank multiport shape mismatch: `{}.{}` has {} members with {} channels, but `{}.{}` has {} members with {} channels",
                            source.container.value, source.variable.value, source_bank, source_port,
                            destination.container.value, destination.variable.value, dest_bank, dest_port),
                        destination.variable.span,
                    ).help("use equal bank sizes and equal port widths; connections match the same member and channel indices"));
                }
                return;
            }
            let source_width = u128::from(*source_bank) * u128::from(*source_port);
            let destination_width = u128::from(*dest_bank) * u128::from(*dest_port);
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

/// Resolved parent/child port shapes. Unresolved endpoints are diagnosed by
/// the normal connection checks and do not produce cascading shape errors.
struct ForwardingEndpoint<'src> {
    name: String,
    span: pest::Span<'src>,
    width: Option<u64>,
    payload: Option<String>,
}

fn validate_forwarding_shapes(
    source: &ForwardingEndpoint<'_>,
    destination: &ForwardingEndpoint<'_>,
    errors: &mut Vec<ValidationError>,
) {
    // Check independently: an unsupported type must not hide a width error.
    if let (Some(from), Some(to)) = (source.width, destination.width) {
        if from != to {
            errors.push(ValidationError::at(
                format!("forwarding endpoint widths differ: `{}` has width {from}, but `{}` has width {to}", source.name, destination.name),
                destination.span,
            ).help("forward parent and child ports with equal widths; implicit expansion or truncation is not supported"));
        }
    }
    if let (Some(from), Some(to)) = (&source.payload, &destination.payload) {
        if from != to {
            errors.push(ValidationError::at(
                format!("forwarding endpoint payload types differ: `{}` has payload type `{from}`, but `{}` has payload type `{to}`", source.name, destination.name),
                destination.span,
            ).help("forward parent and child ports with matching payload types; implicit conversions are not supported"));
        }
    }
}
