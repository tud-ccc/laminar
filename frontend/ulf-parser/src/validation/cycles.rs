//! A reactor must not contain itself, directly or through its children.
use super::ast_validation::ValidationError;
use crate::ast::*;
use std::collections::{BTreeMap, VecDeque};

/// The reactors each reactor instantiates, with the instantiations.
fn children<'a, 'i>(model: &'a Model<'i>) -> BTreeMap<&'a str, Vec<&'a Instantiation<'i>>> {
    let mut graph = BTreeMap::new();
    for reactor in &model.reactors {
        let Some(name) = &reactor.name else { continue };
        let instances = reactor.body.iter().filter_map(|item| match item {
            ReactorBodyItem::Instantiation(i) => Some(i),
            _ => None,
        });
        graph
            .entry(&*name.value)
            .or_insert_with(Vec::new)
            .extend(instances);
    }
    graph
}

/// The shortest chain of reactors from `from` to `to`, both included.
fn path<'a>(
    graph: &BTreeMap<&'a str, Vec<&'a Instantiation<'_>>>,
    from: &'a str,
    to: &str,
) -> Option<Vec<&'a str>> {
    let mut parent: BTreeMap<&str, &str> = BTreeMap::new();
    let mut queue = VecDeque::from([from]);
    while let Some(current) = queue.pop_front() {
        if current == to {
            let mut chain = vec![current];
            while let Some(&p) = parent.get(chain.last().unwrap()) {
                chain.push(p);
            }
            chain.reverse();
            return Some(chain);
        }
        for child in graph.get(current).into_iter().flatten() {
            let next = &*child.reactor.value;
            if next != from && graph.contains_key(next) && !parent.contains_key(next) {
                parent.insert(next, current);
                queue.push_back(next);
            }
        }
    }
    None
}

/// Reports every instantiation that closes a cycle of reactor definitions.
pub fn validate(model: &Model<'_>) -> Vec<ValidationError> {
    let graph = children(model);
    let mut errors = Vec::new();
    for reactor in &model.reactors {
        let Some(name) = &reactor.name else { continue };
        let container = &*name.value;
        for item in &reactor.body {
            let ReactorBodyItem::Instantiation(instance) = item else {
                continue;
            };
            let Some(chain) = path(&graph, &instance.reactor.value, container) else {
                continue;
            };
            let cycle = std::iter::once(container)
                .chain(chain)
                .collect::<Vec<_>>()
                .join(" -> ");
            errors.push(
                ValidationError::at(
                    format!(
                        "instantiation of `{}` in `{container}` is part of a cycle: {cycle}",
                        instance.reactor.value
                    ),
                    instance.reactor.span,
                )
                .help("a reactor cannot contain itself, directly or through its children"),
            );
        }
    }
    errors
}
