use crate::ast::*;
use crate::validation::ast_validation::ValidationError;
use std::borrow::Cow;
use std::collections::BTreeMap;

// Temporary per-bank resource bound for the prototype, not a language limit.
const MAX_BANK_MEMBERS: u64 = 10_000;
// Per original expanded connection, not a language-level limit.
const MAX_CHANNEL_CONNECTIONS: u64 = 10_000;

/// Elaboration of one AST node into ordinary AST nodes. Containers walk their
/// children and splice the results in source order; nodes that need expansion
/// own their own rule. Unchanged nodes are cloned as they are.
pub trait Elaborate<'src> {
    type Output;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output>;
}

/// Result of one node; errors of all children are collected.
pub type Elaborated<T> = Result<T, Vec<ValidationError>>;

/// State shared by the children of one reactor or deployment body.
pub struct ElabContext<'m, 'src> {
    model: &'m Model<'src>,
    /// Instances declared so far, with the member count of banks. Member
    /// names follow from `member_name`, so none are stored. Validation
    /// guarantees that connections follow their instances.
    instances: BTreeMap<String, (Instantiation<'src>, Option<u64>)>,
    /// One line per elaborated node, indented by call depth; shown by
    /// `ulf-parser --stages`.
    pub trace: Vec<String>,
    depth: usize,
}

impl<'m, 'src> ElabContext<'m, 'src> {
    pub fn new(model: &'m Model<'src>) -> Self {
        Self {
            model,
            instances: BTreeMap::new(),
            trace: Vec::new(),
            depth: 0,
        }
    }

    fn note(&mut self, line: String) {
        self.trace
            .push(format!("{}{line}", "  ".repeat(self.depth)));
    }

    /// A fresh scope for one body, nested one level deeper in the trace.
    fn child(&self) -> Self {
        Self {
            depth: self.depth + 1,
            ..Self::new(self.model)
        }
    }
}

impl<'src> Elaborate<'src> for Model<'src> {
    type Output = Model<'src>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        cx.note("Model::elaborate".into());
        // Each body is its own naming and connection scope.
        let mut errors = Vec::new();
        let mut reactors = Vec::new();
        for reactor in &self.reactors {
            let mut body = cx.child();
            match reactor.elaborate(&mut body) {
                Ok(r) => reactors.push(r),
                Err(e) => errors.extend(e),
            }
            cx.trace.append(&mut body.trace);
        }
        let deployment = self.deployment.as_ref().and_then(|d| {
            let mut body = cx.child();
            let result = d.elaborate(&mut body);
            cx.trace.append(&mut body.trace);
            result.map_err(|e| errors.extend(e)).ok()
        });
        if !errors.is_empty() {
            return Err(errors);
        }
        let mut model = self.clone();
        model.reactors = reactors;
        model.deployment = deployment;
        Ok(model)
    }
}

impl<'src> Elaborate<'src> for Reactor<'src> {
    type Output = Reactor<'src>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        let name = self.name.as_ref().map_or("", |n| &*n.value);
        cx.note(format!(
            "Reactor {name}::elaborate  (container, {} body items)",
            self.body.len()
        ));
        Ok(Reactor {
            body: elaborate_body(&self.body, cx)?,
            ..self.clone()
        })
    }
}

impl<'src> Elaborate<'src> for Deployment<'src> {
    type Output = Deployment<'src>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        cx.note(format!(
            "Deployment::elaborate  (container, {} body items)",
            self.body.len()
        ));
        Ok(Deployment {
            body: elaborate_body(&self.body, cx)?,
            ..self.clone()
        })
    }
}

/// Elaborate every child in order, collecting the errors of all children.
fn elaborate_body<'src, T>(items: &[T], cx: &mut ElabContext<'_, 'src>) -> Elaborated<Vec<T>>
where
    T: Elaborate<'src, Output = Vec<T>>,
{
    let mut errors = Vec::new();
    let mut body = Vec::new();
    cx.depth += 1;
    for item in items {
        match item.elaborate(cx) {
            Ok(items) => body.extend(items),
            Err(e) => errors.extend(e),
        }
    }
    cx.depth -= 1;
    if errors.is_empty() {
        Ok(body)
    } else {
        Err(errors)
    }
}

impl<'src> Elaborate<'src> for ReactorBodyItem<'src> {
    type Output = Vec<ReactorBodyItem<'src>>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        Ok(match self {
            Self::Instantiation(i) => i
                .elaborate(cx)?
                .into_iter()
                .map(Self::Instantiation)
                .collect(),
            Self::Connection(c) => c.elaborate(cx)?.into_iter().map(Self::Connection).collect(),
            other => {
                cx.note(format!("{}  -> cloned unchanged", other.summary()));
                vec![other.clone()]
            }
        })
    }
}

impl<'src> Elaborate<'src> for DeploymentBodyItem<'src> {
    type Output = Vec<DeploymentBodyItem<'src>>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        Ok(match self {
            Self::Instantiation(i) => i
                .elaborate(cx)?
                .into_iter()
                .map(Self::Instantiation)
                .collect(),
            Self::Connection(c) => c.elaborate(cx)?.into_iter().map(Self::Connection).collect(),
        })
    }
}

/// A bank `[n] x` becomes the scalar instances `x_0` ... `x_{n-1}`, which keep
/// the bank's source location; a scalar instance stays as is. Names that clash
/// with other declarations are reported by the following validation.
impl<'src> Elaborate<'src> for Instantiation<'src> {
    type Output = Vec<Instantiation<'src>>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        let count = member_count(self).map_err(|e| vec![e])?;
        let members: Vec<_> = match count {
            None => vec![self.clone()],
            Some(count) => (0..count)
                .map(|i| Instantiation {
                    width: None,
                    instance: rename(&self.instance, &member_name(&self.instance.value, i)),
                    ..self.clone()
                })
                .collect(),
        };
        cx.note(match count {
            None => format!("Instantiation::elaborate  {}  -> unchanged", self.summary()),
            Some(_) => format!(
                "Instantiation::elaborate  {}  -> EXPANDED into {}",
                self.summary(),
                members
                    .iter()
                    .map(|m| &*m.instance.value)
                    .collect::<Vec<_>>()
                    .join(", ")
            ),
        });
        cx.instances
            .insert(self.instance.value.to_string(), (self.clone(), count));
        Ok(members)
    }
}

/// A connection between two banks becomes one connection per member pair,
/// `x_i.out -> y_i.in`. Multiport channels stay inside one connection; emission
/// splits them by port width. All copies keep the source location, which
/// identifies their connection group.
impl<'src> Elaborate<'src> for Connection<'src> {
    type Output = Vec<Connection<'src>>;
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        let pairs = member_pairs(cx, self).map_err(|e| vec![e])?;
        let Some(pairs) = pairs else {
            cx.note(format!(
                "Connection::elaborate  {}  -> unchanged",
                self.summary()
            ));
            return Ok(vec![self.clone()]);
        };
        cx.note(format!(
            "Connection::elaborate  {}  -> REPLACED by {} connections",
            self.summary(),
            pairs.len()
        ));
        Ok(pairs
            .into_iter()
            .map(|(from, to)| {
                let mut copy = self.clone();
                for (endpoint, name) in [(&mut copy.lhs.ports[0], from), (&mut copy.rhs[0], to)] {
                    if let VarRef::Dotted(d) = endpoint {
                        d.container = rename(&d.container, &name);
                    }
                }
                copy
            })
            .collect())
    }
}

/// The same identifier, with a generated name and the original location.
fn rename<'src>(id: &Identifier<'src>, name: &str) -> Identifier<'src> {
    Identifier {
        span: id.span,
        value: Cow::Owned(name.to_owned()),
    }
}

/// The deterministic name of member `index` of a bank. Duplicates in the
/// source are rejected by validation before elaboration, and clashes with a
/// generated name by the validation after it.
pub fn member_name(bank: &str, index: u64) -> String {
    format!("{bank}_{index}")
}

/// The member count of a bank; `None` for a scalar instance.
fn member_count(declaration: &Instantiation<'_>) -> Result<Option<u64>, ValidationError> {
    let Some(width) = &declaration.width else {
        return Ok(None);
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
    Ok(Some(count))
}

/// Member names on both sides, paired by index. `Ok(None)` keeps connections
/// without banks unchanged. Shapes outside the prototype are rejected.
fn member_pairs(
    cx: &ElabContext<'_, '_>,
    connection: &Connection<'_>,
) -> Result<Option<Vec<(String, String)>>, ValidationError> {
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
            let (_, members) = cx.instances.get(&*container.value)?;
            members.as_ref().map(|_| container.span)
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
    let (Some((src, src_members)), Some((dst, dst_members))) = (
        cx.instances.get(&*from.container.value),
        cx.instances.get(&*to.container.value),
    ) else {
        return if banked {
            reject("cannot resolve bank connection endpoints")
        } else {
            Ok(None)
        };
    };
    let (Some((width, src_multi)), Some((dst_width, dst_multi))) = (
        port_width(cx.model, src, &from.variable.value, true),
        port_width(cx.model, dst, &to.variable.value, false),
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
    let members = match (src_members, dst_members) {
        (Some(s), Some(d)) if s == d => *s,
        _ if banked => return reject("bank expansion requires two banks of equal width"),
        _ => 1,
    };
    if width != dst_width {
        return reject(if banked {
            "bank expansion requires equal port widths"
        } else {
            unsupported_multiport
        });
    }
    if members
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
    if !banked {
        return Ok(None);
    }
    Ok(Some(
        (0..members)
            .map(|i| {
                (
                    member_name(&from.container.value, i),
                    member_name(&to.container.value, i),
                )
            })
            .collect(),
    ))
}

/// Channel count of a port and whether the port declares an explicit width.
fn port_width(
    model: &Model<'_>,
    instance: &Instantiation<'_>,
    name: &str,
    output: bool,
) -> Option<(u64, bool)> {
    let ports = model.instance_ports(instance, output);
    let port = ports.iter().find(|p| p.name.value == name)?;
    match port.width {
        None => Some((1, false)),
        Some(w) => match w.terms.as_slice() {
            [WidthTerm::Integer(n)] if n.value > 0 && n.value <= i64::MAX as u64 => {
                Some((n.value, true))
            }
            _ => None,
        },
    }
}
