use crate::ast::*;

pub struct Instance<'a, 'src> {
    pub source: &'a Instantiation<'src>,
    pub name: String,
    pub member: Option<u64>,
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
