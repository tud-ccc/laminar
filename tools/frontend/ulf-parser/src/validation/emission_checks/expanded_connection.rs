//! Checks for connections in a successfully elaborated, source-validated model.
use super::{
    checks::{fixed_width, supported_type},
    ValidateForEmission, ValidationContext, ValidationError,
};
use crate::ast::*;
use crate::elaboration::{Channel, EffectiveConnection, Endpoint};

pub(super) fn error(source: &Connection<'_>, message: impl AsRef<str>) -> ValidationError {
    let span = match &source.lhs.ports[0] {
        VarRef::Dotted(d) => d.container.span,
        VarRef::Simple(s) => s.name.span,
        VarRef::Interleaved(i) => i.variable.span,
    };
    ValidationError::at(
        format!(
            "elaboration produced invalid connection: {}",
            message.as_ref()
        ),
        span,
    )
}

impl ValidateForEmission for EffectiveConnection<'_, '_, '_> {
    fn validate_for_emission(
        &self,
        context: &ValidationContext<'_, '_, '_>,
        errors: &mut Vec<ValidationError>,
    ) {
        match self {
            Self::Original { source, .. } => {
                let start = errors.len();
                source.validate_for_emission(context, errors);
                validate_original_shape(source, context, errors);
                for e in &mut errors[start..] {
                    if !e.message.starts_with("elaboration produced") {
                        e.message =
                            format!("elaboration produced invalid connection: {}", e.message);
                    }
                }
            }
            Self::Channel(channel) => validate_channel(channel, context, errors),
        }
    }
}

fn endpoint(
    endpoint: &Endpoint,
    output: bool,
    source: &Connection<'_>,
    context: &ValidationContext<'_, '_, '_>,
    errors: &mut Vec<ValidationError>,
) -> Option<(u64, String, Option<u64>)> {
    let Some(instance) = context.instances.get(endpoint.instance.as_str()) else {
        errors.push(error(
            source,
            format!("instance `{}` is not visible", endpoint.instance),
        ));
        return None;
    };
    let ports = instance.ports(context.model, output);
    let Some(port) = ports.get(endpoint.port) else {
        errors.push(error(
            source,
            format!(
                "{} port index {} is out of bounds on `{}`",
                if output { "output" } else { "input" },
                endpoint.port,
                endpoint.instance
            ),
        ));
        return None;
    };
    let Some(width) = fixed_width(port.width) else {
        errors.push(error(source, "channel port has no fixed positive width"));
        return None;
    };
    if endpoint.channel >= width {
        errors.push(error(
            source,
            format!(
                "channel index {} is out of bounds for `{}` (width {width})",
                endpoint.channel, endpoint.instance
            ),
        ));
    }
    let Some(ty) = supported_type(port.type_ref) else {
        errors.push(error(source, "channel port has unsupported payload type"));
        return None;
    };
    // Coordinates must still refer to the source connection's declared port
    // and instance family, even if another port has an identical type/width.
    let refs = if output {
        &source.lhs.ports
    } else {
        &source.rhs
    };
    if !matches!(refs.as_slice(), [VarRef::Dotted(d)]
        if d.container.value == instance.source.instance.value && d.variable.value == port.name.value)
    {
        errors.push(error(
            source,
            "channel endpoint does not match its source declaration",
        ));
    }
    Some((width, ty, instance.member))
}

fn validate_channel(
    channel: &Channel<'_, '_>,
    context: &ValidationContext<'_, '_, '_>,
    errors: &mut Vec<ValidationError>,
) {
    let from = endpoint(&channel.from, true, channel.source, context, errors);
    let to = endpoint(&channel.to, false, channel.source, context, errors);
    if let (Some((fw, ft, fm)), Some((tw, tt, tm))) = (from, to) {
        if fw != tw {
            errors.push(error(channel.source, "endpoint port widths differ"));
        }
        if ft != tt {
            errors.push(error(channel.source, "endpoint payload types differ"));
        }
        if fm != tm || fm != channel.member || channel.from.channel != channel.to.channel {
            errors.push(error(
                channel.source,
                "endpoints do not preserve pair-wise member/channel indices",
            ));
        }
    }
}

/// IDs enumerate source connections in this scope; a channel group must remain
/// contiguous and complete, including when a whole group was accidentally lost.
pub(super) fn validate_groups(
    model: &Model<'_>,
    scope: &crate::elaboration::Scope<'_, '_>,
    sources: &[&Connection<'_>],
    errors: &mut Vec<ValidationError>,
) {
    // Avoid scanning all bank members for every channel in large groups.
    let instances: std::collections::BTreeMap<_, _> = scope
        .instances()
        .map(|i| (i.name.as_str(), i.effective()))
        .collect();
    let declarations: std::collections::BTreeMap<_, _> = scope
        .instances()
        .map(|i| (&*i.source.instance.value, i))
        .collect();
    let mut counts = vec![0u64; sources.len()];
    let expected: Vec<_> = sources
        .iter()
        .map(|source| {
            let [VarRef::Dotted(from)] = source.lhs.ports.as_slice() else {
                return 1;
            };
            if !matches!(source.rhs.as_slice(), [VarRef::Dotted(_)]) {
                return 1;
            }
            let Some(instance) = declarations.get(&*from.container.value) else {
                return 1;
            };
            let ports = instance.effective().ports(model, true);
            let Some(port) = ports.iter().find(|p| p.name.value == from.variable.value) else {
                return 1;
            };
            fixed_width(instance.source.width.as_ref())
                .unwrap_or(1)
                .saturating_mul(fixed_width(port.width).unwrap_or(1))
        })
        .collect();
    let mut previous = None;
    for view in scope.body.iter().filter_map(|item| item.connection()) {
        let id = view.unique_id();
        if sources
            .get(id)
            .map_or(true, |source| !std::ptr::eq(*source, view.source()))
        {
            errors.push(error(
                view.source(),
                format!("group ID {id} does not match source connection order"),
            ));
            continue;
        }
        if previous.is_some_and(|p| id < p || id > p + 1) || (previous.is_none() && id != 0) {
            errors.push(error(
                view.source(),
                "connection group IDs are not contiguous",
            ));
        }
        previous = Some(id);
        if let EffectiveConnection::Channel(c) = view {
            if let Some(instance) = instances.get(c.from.instance.as_str()) {
                if let Some(port) = instance.ports(model, true).get(c.from.port) {
                    if let Some(width) = fixed_width(port.width) {
                        let ordinal = c
                            .member
                            .unwrap_or(0)
                            .checked_mul(width)
                            .and_then(|n| n.checked_add(c.from.channel));
                        if ordinal != Some(counts[id]) {
                            errors.push(error(
                                c.source,
                                "channel group has missing, repeated or reordered coordinates",
                            ));
                        }
                    }
                }
            }
        }
        counts[id] += 1;
    }
    for (id, source) in sources.iter().enumerate() {
        if counts[id] != expected[id] {
            errors.push(error(
                source,
                format!(
                    "group {id} has {} connections, expected {}",
                    counts[id], expected[id]
                ),
            ));
        }
    }
}

// Original connections must still be scalar on the instance-to-instance path.
// Forwarding compares the parent and child ports rather than dropping the
// simple (parent) endpoint from the width/type comparison.
fn validate_original_shape(
    source: &Connection<'_>,
    context: &ValidationContext<'_, '_, '_>,
    errors: &mut Vec<ValidationError>,
) {
    let mut shapes = Vec::new();
    let forwarding = source
        .lhs
        .ports
        .iter()
        .chain(&source.rhs)
        .any(|v| matches!(v, VarRef::Simple(_)));
    for (refs, output) in [(&source.lhs.ports, true), (&source.rhs, false)] {
        for v in refs {
            let shape = match v {
                VarRef::Dotted(d) => context.instances.get(&*d.container.value).and_then(|i| {
                    let ports = i.ports(context.model, output);
                    ports
                        .iter()
                        .find(|p| p.name.value == d.variable.value)
                        .map(|p| {
                            if !forwarding && (i.width.is_some() || p.width.is_some()) {
                                errors.push(error(
                                    source,
                                    "bank/multiport connection was not expanded",
                                ));
                            }
                            (fixed_width(p.width), supported_type(p.type_ref))
                        })
                }),
                VarRef::Simple(s) => context
                    .reactor_name
                    .and_then(|name| {
                        context
                            .model
                            .reactors
                            .iter()
                            .find(|r| r.name.as_ref().is_some_and(|n| n.value == name.value))
                    })
                    .and_then(|r| {
                        r.body.iter().find_map(|b| match b {
                            ReactorBodyItem::InputPort(p)
                                if output && p.name.value == s.name.value =>
                            {
                                Some((
                                    fixed_width(p.width.as_ref()),
                                    supported_type(p.type_ref.as_ref()),
                                ))
                            }
                            ReactorBodyItem::OutputPort(p)
                                if !output && p.name.value == s.name.value =>
                            {
                                Some((
                                    fixed_width(p.width.as_ref()),
                                    supported_type(p.type_ref.as_ref()),
                                ))
                            }
                            _ => None,
                        })
                    }),
                _ => None,
            };
            if let Some(shape) = shape {
                shapes.push(shape);
            }
        }
    }
    if forwarding {
        if let [(Some(fw), Some(ft)), (Some(tw), Some(tt))] = shapes.as_slice() {
            if fw != tw {
                errors.push(error(source, "forwarding endpoint widths differ"));
            }
            if ft != tt {
                errors.push(error(source, "forwarding endpoint payload types differ"));
            }
        }
    }
}
