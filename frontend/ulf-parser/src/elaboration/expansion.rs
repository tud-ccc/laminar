use super::model::{BodyItem, Channel, ElaboratedModel, Endpoint, Instance, Scope};
use crate::ast::*;
use crate::validation::ast_validation::ValidationError;
use std::collections::BTreeMap;

// Temporary per-bank resource bound for the prototype, not a language limit.
const MAX_BANK_MEMBERS: u64 = 10_000;
// Per original expanded connection, not a language-level limit.
const MAX_CHANNEL_CONNECTIONS: u64 = 10_000;

/// Elaboration of one AST node. Containers walk their children and splice the
/// results in source order; nodes that need expansion own their own rule.
/// Unchanged nodes keep borrowing the original AST.
pub trait Elaborate<'a, 'src> {
    type Output;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output>;
}

/// Result of one node; errors of all children are collected.
pub type Elaborated<T> = Result<T, Vec<ValidationError>>;

type Members<'a, 'src> = BTreeMap<&'a str, (&'a Instantiation<'src>, Vec<String>)>;

/// State shared by the children of one reactor or deployment body.
pub struct ElabContext<'a, 'src> {
    model: &'a Model<'src>,
    /// Members generated so far, for connections that follow their instances.
    members: Members<'a, 'src>,
    /// Group ID of the next source connection.
    next_group: usize,
}

impl<'a, 'src: 'a> ElabContext<'a, 'src> {
    pub fn new(model: &'a Model<'src>) -> Self {
        Self {
            model,
            members: Members::new(),
            next_group: 0,
        }
    }
}

impl<'a, 'src: 'a> Elaborate<'a, 'src> for Model<'src> {
    type Output = ElaboratedModel<'a, 'src>;
    fn elaborate(&'a self, _: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        // Each body is its own naming and connection scope.
        let mut errors = Vec::new();
        let mut reactors = Vec::new();
        for reactor in &self.reactors {
            match reactor.elaborate(&mut ElabContext::new(self)) {
                Ok(scope) => reactors.push(scope),
                Err(e) => errors.extend(e),
            }
        }
        let deployment = self.deployment.as_ref().and_then(|d| {
            d.elaborate(&mut ElabContext::new(self))
                .map_err(|e| errors.extend(e))
                .ok()
        });
        if errors.is_empty() {
            Ok(ElaboratedModel {
                source: self,
                reactors,
                deployment,
            })
        } else {
            Err(errors)
        }
    }
}

impl<'a, 'src: 'a> Elaborate<'a, 'src> for Reactor<'src> {
    type Output = Scope<'a, 'src>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        elaborate_body(&self.body, cx)
    }
}

impl<'a, 'src: 'a> Elaborate<'a, 'src> for Deployment<'src> {
    type Output = Scope<'a, 'src>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        elaborate_body(&self.body, cx)
    }
}

/// Elaborate every child in order, collecting the errors of all children.
fn elaborate_body<'a, 'src: 'a, T>(
    items: &'a [T],
    cx: &mut ElabContext<'a, 'src>,
) -> Elaborated<Scope<'a, 'src>>
where
    T: Elaborate<'a, 'src, Output = Vec<BodyItem<'a, 'src>>>,
{
    let mut errors = Vec::new();
    let mut body = Vec::new();
    for item in items {
        match item.elaborate(cx) {
            Ok(items) => body.extend(items),
            Err(e) => errors.extend(e),
        }
    }
    if errors.is_empty() {
        Ok(Scope { body })
    } else {
        Err(errors)
    }
}

impl<'a, 'src: 'a> Elaborate<'a, 'src> for ReactorBodyItem<'src> {
    type Output = Vec<BodyItem<'a, 'src>>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        match self {
            Self::Instantiation(i) => i.elaborate(cx),
            Self::Connection(c) => c.elaborate(cx),
            other => Ok(vec![BodyItem::Original(other)]),
        }
    }
}

impl<'a, 'src: 'a> Elaborate<'a, 'src> for DeploymentBodyItem<'src> {
    type Output = Vec<BodyItem<'a, 'src>>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        match self {
            Self::Instantiation(i) => i.elaborate(cx),
            Self::Connection(c) => c.elaborate(cx),
        }
    }
}

/// A bank `[n] x` becomes `x_0` ... `x_{n-1}`; a scalar instance stays as is.
/// Names that clash with other declarations are reported by revalidation.
impl<'a, 'src: 'a> Elaborate<'a, 'src> for Instantiation<'src> {
    type Output = Vec<BodyItem<'a, 'src>>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        let names = member_names(self).map_err(|e| vec![e])?;
        let items = names
            .iter()
            .enumerate()
            .map(|(member, name)| {
                BodyItem::Instance(Instance {
                    source: self,
                    name: name.clone(),
                    member: self.width.as_ref().map(|_| member as u64),
                })
            })
            .collect();
        cx.members.insert(&*self.instance.value, (self, names));
        Ok(items)
    }
}

/// A connection touching a bank or a multiport becomes one channel per member
/// and channel; other connections stay as they are. Each source connection
/// takes the next group ID.
impl<'a, 'src: 'a> Elaborate<'a, 'src> for Connection<'src> {
    type Output = Vec<BodyItem<'a, 'src>>;
    fn elaborate(&'a self, cx: &mut ElabContext<'a, 'src>) -> Elaborated<Self::Output> {
        let unique_id = cx.next_group;
        cx.next_group += 1;
        // Validation guarantees that connections follow their instances.
        let channels =
            expand_connection(cx.model, &cx.members, self, unique_id).map_err(|e| vec![e])?;
        match channels {
            Some(channels) => Ok(channels.into_iter().map(BodyItem::Channel).collect()),
            None => Ok(vec![BodyItem::Connection {
                source: self,
                unique_id,
            }]),
        }
    }
}

fn member_names(declaration: &Instantiation<'_>) -> Result<Vec<String>, ValidationError> {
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
        .map(|member| format!("{}_{member}", declaration.instance.value))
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
            let (declaration, _) = members.get(&*container.value)?;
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
        members.get(&*from.container.value),
        members.get(&*to.container.value),
    ) else {
        return if banked {
            reject("cannot resolve bank connection endpoints")
        } else {
            Ok(None)
        };
    };
    let (Some((src_port, width, src_multi)), Some((dst_port, dst_width, dst_multi))) = (
        port(model, src, &*from.variable.value, true),
        port(model, dst, &*to.variable.value, false),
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
            ReactorBodyItem::OutputPort(p) if output => Some((&*p.name.value, &p.width)),
            ReactorBodyItem::InputPort(p) if !output => Some((&*p.name.value, &p.width)),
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
