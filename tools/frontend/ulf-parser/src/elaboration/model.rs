use crate::ast::*;

pub struct Instance<'a, 'src> {
    pub source: &'a Instantiation<'src>,
    pub name: String,
    pub member: Option<u64>,
}

/// Effective instance identity and width consumed by emission validation.
/// Source AST views retain bank widths; expanded views describe scalar members.
/// Parameters and source diagnostics continue to use the original declaration.
pub struct EffectiveInstance<'view, 'ast, 'src> {
    pub source: &'ast Instantiation<'src>,
    pub name: &'view str,
    pub width: Option<&'ast WidthSpec<'src>>,
    pub member: Option<u64>,
}

impl<'view, 'ast, 'src> EffectiveInstance<'view, 'ast, 'src> {
    pub fn from_source(source: &'ast Instantiation<'src>) -> Self
    where
        'src: 'view,
    {
        Self {
            source,
            name: source.instance.value,
            width: source.width.as_ref(),
            member: None,
        }
    }
}

impl<'a, 'src> Instance<'a, 'src> {
    pub fn effective<'view>(&'view self) -> EffectiveInstance<'view, 'a, 'src> {
        EffectiveInstance {
            source: self.source,
            name: &self.name,
            width: None,
            member: self.member,
        }
    }
}

/// One side of a generated connection. `port` is the index in the reactor
/// definition's input or output list; `channel` is the index within that port.
pub struct Endpoint {
    pub instance: String,
    pub port: usize,
    pub channel: u64,
}

pub struct Channel<'a, 'src> {
    pub source: &'a Connection<'src>,
    pub from: Endpoint,
    pub to: Endpoint,
    /// Bank member of the source instance, `None` for a single instance.
    pub member: Option<u64>,
    pub unique_id: usize,
}

/// The expanded body in source order. Unchanged items borrow the original AST.
pub enum BodyItem<'a, 'src> {
    Original(&'a ReactorBodyItem<'src>),
    Instance(Instance<'a, 'src>),
    Connection {
        source: &'a Connection<'src>,
        unique_id: usize,
    },
    Channel(Channel<'a, 'src>),
}

pub struct Scope<'a, 'src> {
    pub body: Vec<BodyItem<'a, 'src>>,
}

pub struct ElaboratedModel<'a, 'src> {
    pub source: &'a Model<'src>,
    pub reactors: Vec<Scope<'a, 'src>>,
    pub deployment: Option<Scope<'a, 'src>>,
}

impl<'a, 'src> Scope<'a, 'src> {
    pub fn instances(&self) -> impl Iterator<Item = &Instance<'a, 'src>> {
        self.body.iter().filter_map(|item| match item {
            BodyItem::Instance(i) => Some(i),
            _ => None,
        })
    }

    pub fn channels(&self) -> impl Iterator<Item = &Channel<'a, 'src>> {
        self.body.iter().filter_map(|item| match item {
            BodyItem::Channel(c) => Some(c),
            _ => None,
        })
    }
}
