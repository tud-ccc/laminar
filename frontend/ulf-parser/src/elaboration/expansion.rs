use crate::ast::*;
use crate::validation::ast_validation::ValidationError;
use std::borrow::Cow;
use std::collections::BTreeMap;
use std::rc::Rc;

// Temporary per-bank resource bound for the prototype, not a language limit.
const MAX_BANK_MEMBERS: u64 = 10_000;
// Per original expanded connection, not a language-level limit.
const MAX_CHANNEL_CONNECTIONS: u64 = 10_000;

/// Result of one node; errors of all children are collected.
pub type Elaborated<T> = Result<T, Vec<ValidationError>>;

/// Elaboration of one AST node into ordinary AST nodes. Containers walk their
/// children and splice the results in source order; nodes that need expansion
/// own their own rule. Unchanged nodes are cloned as they are.
pub trait Elaborate<'src> {
    type Output;

    /// Whether this node and its children need no further expansion. A
    /// reference to a bank does not count: the bank itself is what is left.
    fn is_fully_elaborated(&self) -> bool;

    /// Phase 1, called only when the node is not fully elaborated: records the
    /// declarations of `body` that it replaces. Not every expansion renames
    /// something, so the default records nothing.
    fn declare(&self, _body: &Body, _rewrites: &mut Rewrites) {}

    /// Phase 2: the nodes that replace this one.
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output>;
}

/// A reactor body or the deployment body: the scope of instance names.
#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum Body {
    Reactor(String),
    Deployment,
}

/// A declaration that a round deletes and replaces.
#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
enum Declared {
    /// `instance [n] x` in a body.
    Instance { body: Body, name: String },
}

/// Phase 1 of a round: every deleted declaration of the whole model, with the
/// names that replace it in order. Phase 2 renames references only through
/// this table, so a new transformation adds entries here and the reference
/// sites stay unchanged.
#[derive(Debug, Default)]
pub struct Rewrites(BTreeMap<Declared, Vec<String>>);

impl Rewrites {
    /// Visits every body before any of them is rebuilt, so that phase 2 does
    /// not depend on the order of reactors or of declarations in a body.
    /// Invalid banks get no entry; phase 2 reports them where they are
    /// declared.
    fn collect(model: &Model<'_>) -> Self {
        let mut rewrites = Self::default();
        for reactor in &model.reactors {
            let name = reactor.name.as_ref().map_or("", |n| &*n.value);
            rewrites.declare_all(&Body::Reactor(name.to_owned()), &reactor.body);
        }
        if let Some(deployment) = &model.deployment {
            rewrites.declare_all(&Body::Deployment, &deployment.body);
        }
        rewrites
    }

    fn declare_all<'src>(&mut self, body: &Body, items: &[impl Elaborate<'src>]) {
        for item in items.iter().filter(|item| !item.is_fully_elaborated()) {
            item.declare(body, self);
        }
    }

    /// The names that replace instance `name` of `body`, if it is deleted.
    fn instance(&self, body: &Body, name: &str) -> Option<&[String]> {
        self.0
            .get(&Declared::Instance {
                body: body.clone(),
                name: name.to_owned(),
            })
            .map(Vec::as_slice)
    }

    /// The references that replace `reference` in `body`, in order. A
    /// reference to a declaration that is not replaced comes back unchanged.
    fn rewrite<'src>(&self, body: &Body, reference: &VarRef<'src>) -> Vec<VarRef<'src>> {
        if let VarRef::Dotted(d) = reference {
            if let Some(members) = self.instance(body, &d.container.value) {
                return members
                    .iter()
                    .map(|member| {
                        let mut copy = d.clone();
                        copy.container = rename(&d.container, member);
                        VarRef::Dotted(copy)
                    })
                    .collect();
            }
        }
        vec![reference.clone()]
    }
}

/// State of one round, and of the body being rebuilt in phase 2.
pub struct ElabContext<'m, 'src> {
    model: &'m Model<'src>,
    /// Phase 1, computed once for the whole model.
    rewrites: Rc<Rewrites>,
    /// The body being rebuilt and all of its instance declarations, in any
    /// order.
    body: Body,
    declared: BTreeMap<String, Instantiation<'src>>,
}

impl<'m, 'src> ElabContext<'m, 'src> {
    /// Runs phase 1 for `model`.
    pub fn new(model: &'m Model<'src>) -> Self {
        Self {
            model,
            rewrites: Rc::new(Rewrites::collect(model)),
            body: Body::Deployment,
            declared: BTreeMap::new(),
        }
    }

    /// A fresh scope for one body.
    fn child(&self) -> Self {
        Self {
            model: self.model,
            rewrites: Rc::clone(&self.rewrites),
            body: Body::Deployment,
            declared: BTreeMap::new(),
        }
    }

    /// Enters `body` with the instances it declares.
    fn enter<'a>(&mut self, body: Body, instances: impl Iterator<Item = &'a Instantiation<'src>>)
    where
        'src: 'a,
    {
        self.body = body;
        self.declared = instances
            .map(|i| (i.instance.value.to_string(), i.clone()))
            .collect();
    }

    /// The declaration of instance `name` in the current body and, for a
    /// bank, its member count. `None` for an unknown name or an invalid bank.
    fn instance(&self, name: &str) -> Option<(&Instantiation<'src>, Option<u64>)> {
        let declaration = self.declared.get(name)?;
        let members = self
            .rewrites
            .instance(&self.body, name)
            .map(|m| m.len() as u64);
        if declaration.width.is_some() && members.is_none() {
            return None;
        }
        Some((declaration, members))
    }

    fn rewrite(&self, reference: &VarRef<'src>) -> Vec<VarRef<'src>> {
        self.rewrites.rewrite(&self.body, reference)
    }
}

impl<'src> Elaborate<'src> for Model<'src> {
    type Output = Model<'src>;
    fn is_fully_elaborated(&self) -> bool {
        self.reactors.iter().all(|r| r.is_fully_elaborated())
            && self.deployment.iter().all(|d| d.is_fully_elaborated())
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        // Each body is its own naming and connection scope.
        let mut errors = Vec::new();
        let mut reactors = Vec::new();
        for reactor in &self.reactors {
            match reactor.elaborate(&mut cx.child()) {
                Ok(r) => reactors.push(r),
                Err(e) => errors.extend(e),
            }
        }
        let deployment = self.deployment.as_ref().and_then(|d| {
            d.elaborate(&mut cx.child())
                .map_err(|e| errors.extend(e))
                .ok()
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
    fn is_fully_elaborated(&self) -> bool {
        self.body.iter().all(|item| item.is_fully_elaborated())
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        let name = self.name.as_ref().map_or("", |n| &*n.value);
        cx.enter(
            Body::Reactor(name.to_owned()),
            self.body.iter().filter_map(|item| match item {
                ReactorBodyItem::Instantiation(i) => Some(i),
                _ => None,
            }),
        );
        Ok(Reactor {
            body: elaborate_body(&self.body, cx)?,
            ..self.clone()
        })
    }
}

impl<'src> Elaborate<'src> for Deployment<'src> {
    type Output = Deployment<'src>;
    fn is_fully_elaborated(&self) -> bool {
        self.body.iter().all(|item| item.is_fully_elaborated())
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        cx.enter(
            Body::Deployment,
            self.body.iter().filter_map(|item| match item {
                DeploymentBodyItem::Instantiation(i) => Some(i),
                DeploymentBodyItem::Connection(_) => None,
            }),
        );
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
    for item in items {
        match item.elaborate(cx) {
            Ok(items) => body.extend(items),
            Err(e) => errors.extend(e),
        }
    }
    if errors.is_empty() {
        Ok(body)
    } else {
        Err(errors)
    }
}

/// Evaluates `$do` with the node inside a reactor body item. There is no
/// catch-all, so a new item does not compile until it is listed.
macro_rules! with_node {
    ($item:expr, $node:ident => $do:expr) => {
        match $item {
            ReactorBodyItem::Instantiation($node) => $do,
            ReactorBodyItem::Connection($node) => $do,
            ReactorBodyItem::Reaction($node) => $do,
            ReactorBodyItem::Preamble($node) => $do,
            ReactorBodyItem::Init($node) => $do,
            ReactorBodyItem::StateVar($node) => $do,
            ReactorBodyItem::Method($node) => $do,
            ReactorBodyItem::InputPort($node) => $do,
            ReactorBodyItem::OutputPort($node) => $do,
            ReactorBodyItem::Timer($node) => $do,
            ReactorBodyItem::Action($node) => $do,
        }
    };
}

impl<'src> Elaborate<'src> for ReactorBodyItem<'src> {
    type Output = Vec<ReactorBodyItem<'src>>;
    fn is_fully_elaborated(&self) -> bool {
        with_node!(self, node => node.is_fully_elaborated())
    }
    fn declare(&self, body: &Body, rewrites: &mut Rewrites) {
        with_node!(self, node => node.declare(body, rewrites))
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        Ok(match self {
            Self::Instantiation(i) => i
                .elaborate(cx)?
                .into_iter()
                .map(Self::Instantiation)
                .collect(),
            Self::Connection(c) => c.elaborate(cx)?.into_iter().map(Self::Connection).collect(),
            Self::Reaction(r) => vec![Self::Reaction(r.elaborate(cx)?)],
            Self::Preamble(p) => vec![Self::Preamble(p.elaborate(cx)?)],
            Self::Init(i) => vec![Self::Init(i.elaborate(cx)?)],
            Self::StateVar(s) => vec![Self::StateVar(s.elaborate(cx)?)],
            Self::Method(m) => vec![Self::Method(m.elaborate(cx)?)],
            Self::InputPort(p) => vec![Self::InputPort(p.elaborate(cx)?)],
            Self::OutputPort(p) => vec![Self::OutputPort(p.elaborate(cx)?)],
            Self::Timer(t) => vec![Self::Timer(t.elaborate(cx)?)],
            Self::Action(a) => vec![Self::Action(a.elaborate(cx)?)],
        })
    }
}

/// Reactor body items that nothing expands yet: each is cloned as it is. A
/// rule for one of them replaces its line here.
macro_rules! unchanged {
    ($($node:ident),*) => {$(
        impl<'src> Elaborate<'src> for $node<'src> {
            type Output = $node<'src>;
            fn is_fully_elaborated(&self) -> bool {
                true
            }
            fn elaborate(&self, _: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
                Ok(self.clone())
            }
        }
    )*};
}

unchanged!(Preamble, Init, StateVar, Method, InputPort, OutputPort, Timer, Action);

impl<'src> Elaborate<'src> for DeploymentBodyItem<'src> {
    type Output = Vec<DeploymentBodyItem<'src>>;
    fn is_fully_elaborated(&self) -> bool {
        match self {
            Self::Instantiation(i) => i.is_fully_elaborated(),
            Self::Connection(c) => c.is_fully_elaborated(),
        }
    }
    fn declare(&self, body: &Body, rewrites: &mut Rewrites) {
        match self {
            Self::Instantiation(i) => i.declare(body, rewrites),
            Self::Connection(c) => c.declare(body, rewrites),
        }
    }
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

/// A bank `[n] x` is deleted and replaced by the scalar instances named in
/// phase 1, `x_0` ... `x_{n-1}`, which keep the bank's source location; a
/// scalar instance stays as is. Names that clash with other declarations are
/// reported by the following validation.
impl<'src> Elaborate<'src> for Instantiation<'src> {
    type Output = Vec<Instantiation<'src>>;
    fn is_fully_elaborated(&self) -> bool {
        self.width.is_none()
    }
    fn declare(&self, body: &Body, rewrites: &mut Rewrites) {
        if let Ok(Some(count)) = member_count(self) {
            let bank = &self.instance.value;
            rewrites.0.insert(
                Declared::Instance {
                    body: body.clone(),
                    name: bank.to_string(),
                },
                (0..count).map(|i| member_name(bank, i)).collect(),
            );
        }
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        member_count(self).map_err(|e| vec![e])?;
        Ok(match cx.rewrites.instance(&cx.body, &self.instance.value) {
            None => vec![self.clone()],
            Some(names) => names
                .iter()
                .map(|name| Instantiation {
                    width: None,
                    instance: rename(&self.instance, name),
                    ..self.clone()
                })
                .collect(),
        })
    }
}

/// A connection between two banks becomes one connection per member pair,
/// `x_i.out -> y_i.in`: both endpoints are rewritten through phase 1 and
/// zipped. Multiport channels stay inside one connection; emission splits
/// them by port width. All copies keep the source location for diagnostics.
impl<'src> Elaborate<'src> for Connection<'src> {
    type Output = Vec<Connection<'src>>;
    fn is_fully_elaborated(&self) -> bool {
        true
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        if !check_bank_connection(cx, self).map_err(|e| vec![e])? {
            return Ok(vec![self.clone()]);
        }
        let from = cx.rewrite(&self.lhs.ports[0]);
        let to = cx.rewrite(&self.rhs[0]);
        assert_eq!(from.len(), to.len(), "checked: banks of equal width");
        Ok(from
            .into_iter()
            .zip(to)
            .map(|(from, to)| {
                let mut copy = self.clone();
                copy.lhs.ports[0] = from;
                copy.rhs[0] = to;
                copy
            })
            .collect())
    }
}

/// A reaction keeps its body, which is opaque target code; each reference in
/// its source, observer and effect lists is replaced by the references that
/// phase 1 gives for it, in place: `reaction(x.out)` on a bank `[3] x` becomes
/// `reaction(x_0.out, x_1.out, x_2.out)`.
impl<'src> Elaborate<'src> for Reaction<'src> {
    type Output = Reaction<'src>;
    fn is_fully_elaborated(&self) -> bool {
        true
    }
    fn elaborate(&self, cx: &mut ElabContext<'_, 'src>) -> Elaborated<Self::Output> {
        let rewrite_all = |refs: &[VarRef<'src>]| -> Vec<VarRef<'src>> {
            refs.iter().flat_map(|r| cx.rewrite(r)).collect()
        };
        let sources = self
            .sources
            .iter()
            .flat_map(|t| match t {
                TriggerRef::Var(v) => rewrite_all(std::slice::from_ref(v))
                    .into_iter()
                    .map(TriggerRef::Var)
                    .collect(),
                builtin => vec![builtin.clone()],
            })
            .collect();
        let observers = self.observers.as_ref().map(|o| ReactionObserver {
            value: rewrite_all(&o.value),
        });
        let effects = self.effects.as_ref().map(|e| ReactionEffects {
            value: rewrite_all(&e.value),
        });
        Ok(Reaction {
            sources,
            observers,
            effects,
            ..self.clone()
        })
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

/// Whether `connection` joins two banks and must be rewritten. Connections
/// without banks stay unchanged. Shapes outside the prototype are rejected.
fn check_bank_connection(
    cx: &ElabContext<'_, '_>,
    connection: &Connection<'_>,
) -> Result<bool, ValidationError> {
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
            let (_, members) = cx.instance(&container.value)?;
            members.map(|_| container.span)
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
            None => Ok(false),
        };
    };
    let reject = |message| Err(ValidationError::at(message, from.container.span));
    let (Some((src, src_members)), Some((dst, dst_members))) = (
        cx.instance(&from.container.value),
        cx.instance(&to.container.value),
    ) else {
        return if banked {
            reject("cannot resolve bank connection endpoints")
        } else {
            Ok(false)
        };
    };
    let (Some((width, src_multi)), Some((dst_width, dst_multi))) = (
        port_width(cx.model, src, &from.variable.value, true),
        port_width(cx.model, dst, &to.variable.value, false),
    ) else {
        return if banked {
            reject("bank expansion requires fixed-width output and input ports")
        } else {
            Ok(false)
        };
    };
    if !banked && !src_multi && !dst_multi {
        return Ok(false);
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
        (Some(s), Some(d)) if s == d => s,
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
    Ok(banked)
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
