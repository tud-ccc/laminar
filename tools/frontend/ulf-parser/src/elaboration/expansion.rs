use super::model::{BodyItem, Channel, Endpoint, Instance, Scope};
use crate::ast::*;
use crate::validation::ast_validation::ValidationError;
use std::collections::{BTreeMap, BTreeSet};

// Temporary per-bank resource bound for the prototype, not a language limit.
const MAX_BANK_MEMBERS: u64 = 10_000;
// Per original expanded connection, not a language-level limit.
const MAX_CHANNEL_CONNECTIONS: u64 = 10_000;

/// An instance declaration supplies the scalar members it contributes to a
/// scope. The scope walker remains responsible for reserving names and for
/// resolving connections between declarations.
pub trait ElaborateInstances {
    fn elaborate_instances(
        &self,
        reserved: &mut BTreeSet<String>,
    ) -> Result<Vec<String>, ValidationError>;
}

impl ElaborateInstances for Instantiation<'_> {
    fn elaborate_instances(
        &self,
        reserved: &mut BTreeSet<String>,
    ) -> Result<Vec<String>, ValidationError> {
        member_names(self, reserved)
    }
}

/// A body item of either a reactor or the deployment.
pub enum SourceItem<'a, 'src> {
    Instance(&'a Instantiation<'src>),
    Connection(&'a Connection<'src>),
    Other(&'a ReactorBodyItem<'src>),
}

type Members<'a, 'src> = BTreeMap<&'src str, (&'a Instantiation<'src>, Vec<String>)>;

/// Expand one body, replacing each item at its original position.
/// `reserved` holds the parent's other declared names, even later ones.
/// Shapes outside the prototype are normally rejected by validation first.
pub fn expand_scope<'a, 'src>(
    model: &'a Model<'src>,
    items: &[SourceItem<'a, 'src>],
    reserved: impl IntoIterator<Item = &'src str>,
) -> Result<Scope<'a, 'src>, Vec<ValidationError>> {
    let mut errors = Vec::new();
    let instance_names = items.iter().filter_map(|item| match item {
        SourceItem::Instance(i) => Some(i.instance.value),
        _ => None,
    });
    let mut reserved: BTreeSet<String> = reserved
        .into_iter()
        .chain(instance_names)
        .map(str::to_owned)
        .collect();
    // Validation guarantees that connections follow their instances.
    let mut members = Members::new();
    let mut body = Vec::new();
    let mut unique_id = 0;
    for item in items {
        match item {
            SourceItem::Instance(declaration) => {
                match declaration.elaborate_instances(&mut reserved) {
                    Ok(names) => {
                        body.extend(names.iter().enumerate().map(|(member, name)| {
                            BodyItem::Instance(Instance {
                                source: declaration,
                                name: name.clone(),
                                member: declaration.width.as_ref().map(|_| member as u64),
                            })
                        }));
                        members.insert(declaration.instance.value, (*declaration, names));
                    }
                    Err(error) => errors.push(error),
                }
            }
            SourceItem::Connection(connection) => {
                match expand_connection(model, &members, connection, unique_id) {
                    Ok(Some(channels)) => body.extend(channels.into_iter().map(BodyItem::Channel)),
                    Ok(None) => body.push(BodyItem::Connection {
                        source: connection,
                        unique_id,
                    }),
                    Err(error) => errors.push(error),
                }
                unique_id += 1;
            }
            SourceItem::Other(item) => body.push(BodyItem::Original(item)),
        }
    }
    if errors.is_empty() {
        Ok(Scope { body })
    } else {
        Err(errors)
    }
}

fn member_names(
    declaration: &Instantiation<'_>,
    reserved: &mut BTreeSet<String>,
) -> Result<Vec<String>, ValidationError> {
    let Some(width) = &declaration.width else {
        return Ok(vec![declaration.instance.value.to_string()]);
    };
    let count = match width.terms.as_slice() {
        [WidthTerm::Integer(n)] if n.value > 0 && n.value <= MAX_BANK_MEMBERS => n.value,
        _ => {
            return Err(ValidationError::at(
                "bank expansion requires a fixed width between 1 and 10000",
                declaration.instance.span,
            ))
        }
    };
    Ok((0..count)
        .map(|member| {
            let base = format!("{}_{member}", declaration.instance.value);
            let mut name = base.clone();
            let mut suffix = 1;
            while !reserved.insert(name.clone()) {
                name = format!("{base}_{suffix}");
                suffix += 1;
            }
            name
        })
        .collect())
}

/// Pair equal bank members and equal port channels by index. `Ok(None)` keeps
/// scalar connections and parent-port forwarding on their existing path.
fn expand_connection<'a, 'src>(
    model: &Model<'src>,
    members: &Members<'a, 'src>,
    connection: &'a Connection<'src>,
    unique_id: usize,
) -> Result<Option<Vec<Channel<'a, 'src>>>, ValidationError> {
    let bank_span = connection
        .lhs
        .ports
        .iter()
        .chain(&connection.rhs)
        .find_map(|v| {
            let container = match v {
                VarRef::Dotted(d) => Some(&d.container),
                VarRef::Interleaved(i) => i.container.as_ref(),
                VarRef::Simple(_) => None,
            }?;
            let (declaration, _) = members.get(container.value)?;
            declaration.width.as_ref().map(|_| container.span)
        });
    let banked = bank_span.is_some();
    let ([VarRef::Dotted(from)], [VarRef::Dotted(to)]) =
        (connection.lhs.ports.as_slice(), connection.rhs.as_slice())
    else {
        return match bank_span {
            Some(span) => Err(ValidationError::at(
                "bank expansion supports only one instance.port endpoint on each side",
                span,
            )),
            None => Ok(None),
        };
    };
    let reject = |message| Err(ValidationError::at(message, from.container.span));
    let (Some((src, src_names)), Some((dst, dst_names))) = (
        members.get(from.container.value),
        members.get(to.container.value),
    ) else {
        return if banked {
            reject("cannot resolve bank connection endpoints")
        } else {
            Ok(None)
        };
    };
    let (Some((src_port, width, src_multi)), Some((dst_port, dst_width, dst_multi))) = (
        port(model, src, from.variable.value, true),
        port(model, dst, to.variable.value, false),
    ) else {
        return if banked {
            reject("bank expansion requires fixed-width output and input ports")
        } else {
            Ok(None)
        };
    };
    if !banked && !src_multi && !dst_multi {
        return Ok(None);
    }
    let unsupported_multiport = "multiport expansion requires an equal-width one-to-one connection";
    if connection.lhs.iterated.is_some()
        || connection.physical_port.is_some()
        || from.alias.is_some()
        || to.alias.is_some()
    {
        return reject(if banked {
            "bank expansion does not support broadcast, physical connections or aliases"
        } else {
            unsupported_multiport
        });
    }
    if banked && (src.width.is_none() || dst.width.is_none() || src_names.len() != dst_names.len())
    {
        return reject("bank expansion requires two banks of equal width");
    }
    if width != dst_width {
        return reject(if banked {
            "bank expansion requires equal port widths"
        } else {
            unsupported_multiport
        });
    }
    if (src_names.len() as u64)
        .checked_mul(width)
        .filter(|n| *n <= MAX_CHANNEL_CONNECTIONS)
        .is_none()
    {
        return reject(if banked {
            "bank connection expansion exceeds the limit of 10000 channel connections"
        } else {
            "multiport connection expansion exceeds the limit of 10000 channel connections"
        });
    }
    let channels = src_names
        .iter()
        .zip(dst_names)
        .enumerate()
        .flat_map(|(member, (src_name, dst_name))| {
            (0..width).map(move |channel| Channel {
                source: connection,
                from: Endpoint {
                    instance: src_name.clone(),
                    port: src_port,
                    channel,
                },
                to: Endpoint {
                    instance: dst_name.clone(),
                    port: dst_port,
                    channel,
                },
                member: src.width.as_ref().map(|_| member as u64),
                unique_id,
            })
        })
        .collect();
    Ok(Some(channels))
}

/// Port index in the reactor definition, channel count, and whether the port
/// declares an explicit width.
fn port(
    model: &Model<'_>,
    instance: &Instantiation<'_>,
    name: &str,
    output: bool,
) -> Option<(usize, u64, bool)> {
    let reactor = model.reactors.iter().find(|r| {
        r.name
            .as_ref()
            .is_some_and(|n| n.value == instance.reactor.value)
    })?;
    let (index, width) = reactor
        .body
        .iter()
        .filter_map(|item| match item {
            ReactorBodyItem::OutputPort(p) if output => Some((p.name.value, &p.width)),
            ReactorBodyItem::InputPort(p) if !output => Some((p.name.value, &p.width)),
            _ => None,
        })
        .enumerate()
        .find_map(|(index, (port, width))| (port == name).then_some((index, width)))?;
    match width {
        None => Some((index, 1, false)),
        Some(w) => match w.terms.as_slice() {
            [WidthTerm::Integer(n)] if n.value > 0 && n.value <= i64::MAX as u64 => {
                Some((index, n.value, true))
            }
            _ => None,
        },
    }
}
