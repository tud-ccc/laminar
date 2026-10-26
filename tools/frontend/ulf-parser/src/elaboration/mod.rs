//! Bank expansion plans consumed by MLIR emission.
//!
//! Call after AST validation. Source nodes remain borrowed so parameter
//! assignments, annotations, delays and source locations are not lost.
use crate::ast::*;
use crate::validation::ast_validation::ValidationError;
use std::collections::{BTreeMap, BTreeSet};

// Temporary per-bank resource bound for the prototype, not a language limit.
const MAX_BANK_MEMBERS: u64 = 10_000;

pub struct Instance<'a, 'src> {
    pub source: &'a Instantiation<'src>,
    pub name: String,
    pub member: Option<u64>,
}

pub struct Channel<'a, 'src> {
    pub source: &'a Connection<'src>,
    pub source_instance: String,
    pub destination_instance: String,
    pub source_port: &'a Identifier<'src>,
    pub destination_port: &'a Identifier<'src>,
    pub unique_id: usize,
}

pub enum ExpandedConnection<'a, 'src> {
    Unchanged(&'a Connection<'src>),
    Channels(Vec<Channel<'a, 'src>>),
}

#[derive(Clone, Copy)]
pub enum OriginalBodyItem<'a, 'src> {
    Reactor(&'a ReactorBodyItem<'src>),
    Deployment(&'a DeploymentBodyItem<'src>),
}

/// An ordered view of the expanded body. Generated nodes live in Scope;
/// unchanged nodes still borrow the original AST. No self-references are stored.
pub enum BodyItem<'plan, 'a, 'src> {
    Original(OriginalBodyItem<'a, 'src>),
    Instance(&'plan Instance<'a, 'src>),
    Connection {
        source: &'a Connection<'src>,
        unique_id: usize,
    },
    Channel(&'plan Channel<'a, 'src>),
}

pub struct Scope<'a, 'src> {
    pub instances: Vec<Instance<'a, 'src>>,
    pub connections: Vec<ExpandedConnection<'a, 'src>>,
    declarations: Vec<&'a Instantiation<'src>>,
    original_connections: Vec<&'a Connection<'src>>,
    reserved_names: BTreeSet<String>,
    original_body: Vec<OriginalBodyItem<'a, 'src>>,
}

pub struct ElaboratedModel<'a, 'src> {
    pub source: &'a Model<'src>,
    pub reactors: Vec<Scope<'a, 'src>>,
    pub deployment: Option<Scope<'a, 'src>>,
}

/// AST validation must succeed first. Collect independent scope errors before
/// emission; generated-plan failures are compiler errors, not source errors.
pub fn elaborate<'a, 'src>(
    model: &'a Model<'src>,
) -> Result<ElaboratedModel<'a, 'src>, Vec<ValidationError>> {
    let mut errors = Vec::new();
    let mut reactors = Vec::new();
    for reactor in &model.reactors {
        let mut declarations = Vec::new();
        let mut connections = Vec::new();
        let mut reserved = Vec::new();
        if let Some(params) = &reactor.params {
            reserved.extend(params.params.iter().map(|p| p.name.value));
        }
        for item in &reactor.body {
            match item {
                ReactorBodyItem::Instantiation(i) => declarations.push(i),
                ReactorBodyItem::Connection(c) => connections.push(c),
                ReactorBodyItem::InputPort(p) => reserved.push(p.name.value),
                ReactorBodyItem::OutputPort(p) => reserved.push(p.name.value),
                ReactorBodyItem::StateVar(s) => reserved.push(s.name.value),
                ReactorBodyItem::Timer(t) => reserved.push(t.name.value),
                ReactorBodyItem::Action(a) => reserved.push(a.name.value),
                ReactorBodyItem::Reaction(r) => {
                    if let Some(name) = &r.name {
                        reserved.push(name.value);
                    }
                }
                _ => {}
            }
        }
        for item in &reactor.body {
            if let ReactorBodyItem::Reaction(r) = item {
                let references = r
                    .sources
                    .iter()
                    .filter_map(|s| match s {
                        TriggerRef::Var(v) => Some(v),
                        _ => None,
                    })
                    .chain(r.observers.iter().flat_map(|o| &o.value))
                    .chain(r.effects.iter().flat_map(|e| &e.value));
                for reference in references {
                    let id = match reference {
                        VarRef::Simple(s) => Some(&s.name),
                        VarRef::Dotted(d) => Some(&d.container),
                        VarRef::Interleaved(i) => i.container.as_ref(),
                    };
                    if let Some(id) = id {
                        if declarations
                            .iter()
                            .any(|i| i.width.is_some() && i.instance.value == id.value)
                        {
                            errors.push(ValidationError::at(
                                format!("reaction reference to bank `{}` is not supported by elaboration yet", id.value), id.span
                            ).help("the first version expands bank connections only; use explicit scalar instances for reaction references"));
                        }
                    }
                }
            }
        }
        match expand_scope(model, &declarations, &connections, reserved) {
            Ok(mut scope) => {
                scope.original_body = reactor.body.iter().map(OriginalBodyItem::Reactor).collect();
                reactors.push(scope);
            }
            Err(scope_errors) => errors.extend(scope_errors),
        }
    }
    let mut deployment = None;
    if let Some(d) = &model.deployment {
        let declarations: Vec<_> = d
            .body
            .iter()
            .filter_map(|item| match item {
                DeploymentBodyItem::Instantiation(i) => Some(i),
                _ => None,
            })
            .collect();
        let connections: Vec<_> = d
            .body
            .iter()
            .filter_map(|item| match item {
                DeploymentBodyItem::Connection(c) => Some(c),
                _ => None,
            })
            .collect();
        match expand_scope(model, &declarations, &connections, []) {
            Ok(mut scope) => {
                scope.original_body = d.body.iter().map(OriginalBodyItem::Deployment).collect();
                deployment = Some(scope);
            }
            Err(scope_errors) => errors.extend(scope_errors),
        }
    }
    if !errors.is_empty() {
        return Err(errors);
    }
    let expanded = ElaboratedModel {
        source: model,
        reactors,
        deployment,
    };
    for scope in expanded.reactors.iter().chain(expanded.deployment.iter()) {
        errors.extend(scope.validate());
    }
    if errors.is_empty() {
        Ok(expanded)
    } else {
        Err(errors)
    }
}

impl<'a, 'src> Scope<'a, 'src> {
    pub fn body(&self) -> Vec<BodyItem<'_, 'a, 'src>> {
        let mut body = Vec::new();
        for original in &self.original_body {
            let instance = match original {
                OriginalBodyItem::Reactor(ReactorBodyItem::Instantiation(i))
                | OriginalBodyItem::Deployment(DeploymentBodyItem::Instantiation(i)) => Some(i),
                _ => None,
            };
            if let Some(instance) = instance {
                body.extend(
                    self.instances
                        .iter()
                        .filter(|i| std::ptr::eq(i.source, instance))
                        .map(BodyItem::Instance),
                );
                continue;
            }
            let connection = match original {
                OriginalBodyItem::Reactor(ReactorBodyItem::Connection(c))
                | OriginalBodyItem::Deployment(DeploymentBodyItem::Connection(c)) => Some(c),
                _ => None,
            };
            if let Some(connection) = connection {
                // Expansion keeps one connection group per original declaration.
                let index = self
                    .original_connections
                    .iter()
                    .position(|c| std::ptr::eq(*c, connection))
                    .expect("validated connection belongs to its scope");
                match &self.connections[index] {
                    ExpandedConnection::Unchanged(source) => body.push(BodyItem::Connection {
                        source,
                        unique_id: index,
                    }),
                    ExpandedConnection::Channels(channels) => {
                        body.extend(channels.iter().map(BodyItem::Channel))
                    }
                }
            } else {
                body.push(BodyItem::Original(*original));
            }
        }
        body
    }
}

impl Scope<'_, '_> {
    /// Check generated identities and channel pairing without rerunning the
    /// source-level diagnostics. The AST already guarantees port/type validity.
    pub fn validate(&self) -> Vec<ValidationError> {
        let mut errors = Vec::new();
        let mut names = BTreeMap::new();
        let internal = |message: &str, span| {
            ValidationError::at(format!("internal elaboration error: {message}"), span)
        };
        for i in &self.instances {
            let valid_name = i.name.bytes().enumerate().all(|(n, c)| {
                c == b'_' || c.is_ascii_alphabetic() || (n > 0 && c.is_ascii_digit())
            });
            if i.name.is_empty()
                || !valid_name
                || names.insert(i.name.as_str(), i).is_some()
                || (i.member.is_some() && self.reserved_names.contains(&i.name))
            {
                errors.push(internal(
                    "invalid or duplicate generated instance name",
                    i.source.instance.span,
                ));
            }
            if !self.declarations.iter().any(|d| std::ptr::eq(*d, i.source)) {
                errors.push(internal(
                    "instance has no original declaration",
                    i.source.instance.span,
                ));
            }
        }
        for declaration in &self.declarations {
            let actual: Vec<_> = self
                .instances
                .iter()
                .filter(|i| std::ptr::eq(i.source, *declaration))
                .collect();
            let expected = match &declaration.width {
                Some(w) => match w.terms.as_slice() {
                    [WidthTerm::Integer(n)] => n.value as usize,
                    _ => 0,
                },
                None => 1,
            };
            if actual.len() != expected
                || actual.iter().enumerate().any(|(n, i)| {
                    i.member != declaration.width.as_ref().map(|_| n as u64)
                        || (i.member.is_none() && i.name != declaration.instance.value)
                })
            {
                errors.push(internal(
                    "bank member count or ordering is inconsistent",
                    declaration.instance.span,
                ));
            }
        }
        for (unique_id, original) in self.original_connections.iter().enumerate() {
            let span = match original.lhs.ports.first() {
                Some(VarRef::Dotted(d)) => d.container.span,
                Some(VarRef::Simple(s)) => s.name.span,
                Some(VarRef::Interleaved(i)) => i.variable.span,
                None => continue,
            };
            let valid = match self.connections.get(unique_id) {
                Some(ExpandedConnection::Unchanged(c)) => std::ptr::eq(*c, *original),
                Some(ExpandedConnection::Channels(channels)) => {
                    match (original.lhs.ports.as_slice(), original.rhs.as_slice()) {
                        ([VarRef::Dotted(from)], [VarRef::Dotted(to)]) => {
                            let expected = self
                                .instances
                                .iter()
                                .filter(|i| i.source.instance.value == from.container.value)
                                .count();
                            !channels.is_empty()
                                && channels.len() == expected
                                && channels.iter().enumerate().all(|(n, c)| {
                                    let endpoints = [
                                        (c.source_instance.as_str(), from.container.value),
                                        (c.destination_instance.as_str(), to.container.value),
                                    ];
                                    c.unique_id == unique_id
                                        && std::ptr::eq(c.source, *original)
                                        && std::ptr::eq(c.source_port, &from.variable)
                                        && std::ptr::eq(c.destination_port, &to.variable)
                                        && endpoints.iter().all(|(name, owner)| {
                                            names.get(name).is_some_and(|i| {
                                                i.source.instance.value == *owner
                                                    && i.member == Some(n as u64)
                                            })
                                        })
                                })
                        }
                        _ => false,
                    }
                }
                None => false,
            };
            if !valid {
                errors.push(internal(
                    "connection targets or channel count are inconsistent",
                    span,
                ));
            }
        }
        if self.connections.len() > self.original_connections.len() {
            if let Some(i) = self.instances.first() {
                errors.push(internal(
                    "unexpected generated connection group",
                    i.source.instance.span,
                ));
            }
        }
        errors
    }
}

/// Reserved names include all declarations in the parent, even later ones.
/// Width and reference errors are normally rejected by validation first.
pub fn expand_scope<'a, 'src>(
    model: &'a Model<'src>,
    declarations: &[&'a Instantiation<'src>],
    connections: &[&'a Connection<'src>],
    reserved_names: impl IntoIterator<Item = &'a str>,
) -> Result<Scope<'a, 'src>, Vec<ValidationError>> {
    let mut errors = Vec::new();
    let mut reserved: BTreeSet<String> = reserved_names.into_iter().map(str::to_owned).collect();
    reserved.extend(declarations.iter().map(|i| i.instance.value.to_string()));
    let reserved_names = reserved.clone();
    let mut instances = Vec::new();
    let mut members = BTreeMap::new();
    for declaration in declarations {
        let width = match &declaration.width {
            None => 1,
            Some(width) => match width.terms.as_slice() {
                [WidthTerm::Integer(n)] if n.value > 0 && n.value <= MAX_BANK_MEMBERS => n.value,
                _ => {
                    errors.push(ValidationError::at(
                        "bank expansion requires a fixed width between 1 and 10000",
                        declaration.instance.span,
                    ));
                    continue;
                }
            },
        };
        let mut names = Vec::new();
        for member in 0..width {
            let name = if declaration.width.is_some() {
                let base = format!("{}_{}", declaration.instance.value, member);
                let mut candidate = base.clone();
                let mut suffix = 1;
                while !reserved.insert(candidate.clone()) {
                    candidate = format!("{base}_{suffix}");
                    suffix += 1;
                }
                candidate
            } else {
                declaration.instance.value.to_string()
            };
            names.push(name.clone());
            instances.push(Instance {
                source: declaration,
                name,
                member: declaration.width.as_ref().map(|_| member),
            });
        }
        members.insert(declaration.instance.value, (*declaration, names));
    }
    let mut expanded = Vec::new();
    for (unique_id, connection) in connections.iter().enumerate() {
        let touches_bank = connection.lhs.ports.iter().chain(&connection.rhs).any(|v| {
            let container = match v {
                VarRef::Dotted(d) => Some(d.container.value),
                VarRef::Interleaved(i) => i.container.as_ref().map(|c| c.value),
                _ => None,
            };
            container.is_some_and(|name| {
                declarations
                    .iter()
                    .any(|i| i.instance.value == name && i.width.is_some())
            })
        });
        if !touches_bank {
            expanded.push(ExpandedConnection::Unchanged(connection));
            continue;
        }
        let ([VarRef::Dotted(from)], [VarRef::Dotted(to)]) =
            (connection.lhs.ports.as_slice(), connection.rhs.as_slice())
        else {
            let bank = declarations.iter().find(|i| i.width.is_some()).unwrap();
            errors.push(ValidationError::at(
                "bank expansion supports only one instance.port endpoint on each side",
                bank.instance.span,
            ));
            continue;
        };
        let reject = |message| ValidationError::at(message, from.container.span);
        if connection.lhs.iterated.is_some()
            || connection.physical_port.is_some()
            || from.alias.is_some()
            || to.alias.is_some()
        {
            errors.push(reject(
                "bank expansion does not support broadcast, physical connections or aliases",
            ));
            continue;
        }
        let (Some((src, src_names)), Some((dst, dst_names))) = (
            members.get(from.container.value),
            members.get(to.container.value),
        ) else {
            errors.push(reject("cannot resolve bank connection endpoints"));
            continue;
        };
        if src.width.is_none() || dst.width.is_none() || src_names.len() != dst_names.len() {
            errors.push(reject("bank expansion requires two banks of equal width"));
            continue;
        }
        let scalar_port = |instance: &Instantiation<'_>, port: &str, output: bool| {
            model
                .reactors
                .iter()
                .find(|r| {
                    r.name
                        .as_ref()
                        .is_some_and(|n| n.value == instance.reactor.value)
                })
                .and_then(|r| {
                    r.body.iter().find_map(|item| match item {
                        ReactorBodyItem::OutputPort(p) if output && p.name.value == port => {
                            Some(p.width.is_none())
                        }
                        ReactorBodyItem::InputPort(p) if !output && p.name.value == port => {
                            Some(p.width.is_none())
                        }
                        _ => None,
                    })
                })
                == Some(true)
        };
        if !scalar_port(src, from.variable.value, true)
            || !scalar_port(dst, to.variable.value, false)
        {
            errors.push(reject("bank expansion requires scalar output and input ports; multiports are not supported yet"));
            continue;
        }
        expanded.push(ExpandedConnection::Channels(
            src_names
                .iter()
                .zip(dst_names)
                .map(|(src, dst)| Channel {
                    source: connection,
                    source_instance: src.clone(),
                    destination_instance: dst.clone(),
                    source_port: &from.variable,
                    destination_port: &to.variable,
                    unique_id,
                })
                .collect(),
        ));
    }
    if errors.is_empty() {
        Ok(Scope {
            instances,
            connections: expanded,
            declarations: declarations.to_vec(),
            original_connections: connections.to_vec(),
            reserved_names,
            original_body: Vec::new(),
        })
    } else {
        Err(errors)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use from_pest::FromPest;
    use pest::Parser;

    fn check(source: &str, inspect: impl FnOnce(&Model<'_>)) {
        let mut pairs = crate::LfParser::parse(crate::Rule::model, source).unwrap();
        let model = Model::from_pest(&mut pairs).unwrap();
        inspect(&model);
    }

    fn deployment<'a, 'src>(
        model: &'a Model<'src>,
    ) -> Result<Scope<'a, 'src>, Vec<ValidationError>> {
        let body = &model.deployment.as_ref().unwrap().body;
        let instances: Vec<_> = body
            .iter()
            .filter_map(|b| match b {
                DeploymentBodyItem::Instantiation(i) => Some(i),
                _ => None,
            })
            .collect();
        let connections: Vec<_> = body
            .iter()
            .filter_map(|b| match b {
                DeploymentBodyItem::Connection(c) => Some(c),
                _ => None,
            })
            .collect();
        expand_scope(model, &instances, &connections, [])
    }

    const BANKS: &str = "reactor A(p:int=32) { output out:int } reactor B { input inp:int } deployment { instance [3] x:A=A(p=42) instance [3] y:B=B() x.out -> y.inp after 10 msec }";

    #[test]
    fn expanded_body_preserves_state_and_parameter_visibility() {
        check("reactor A(p:int=0) { output o:int } reactor B { input i:int } reactor Host { state n:int=42; instance [2] x:A=A(p=n) timer t(0,1sec) instance [2] y:B=B() x.o -> y.i reaction(t) {= original_body(); =} }", |model| {
            let plan = elaborate(model).unwrap();
            assert!(std::ptr::eq(plan.source, model));
            let body = plan.reactors[2].body();
            assert_eq!(body.len(), 9);
            assert!(matches!(body[0], BodyItem::Original(OriginalBodyItem::Reactor(ReactorBodyItem::StateVar(_)))));
            for (index, name) in [(1, "x_0"), (2, "x_1"), (4, "y_0"), (5, "y_1")] {
                let BodyItem::Instance(i) = &body[index] else { panic!() };
                assert_eq!(i.name, name);
            }
            let BodyItem::Instance(i) = &body[1] else { panic!() };
            assert!(matches!(&i.source.assignments[0].initializer.expr, Expression::ParamRef(p) if p.name.value == "n"));
            assert!(matches!(body[3], BodyItem::Original(OriginalBodyItem::Reactor(ReactorBodyItem::Timer(_)))));
            for index in [6, 7] { assert!(matches!(body[index], BodyItem::Channel(_))); }
            let BodyItem::Original(OriginalBodyItem::Reactor(ReactorBodyItem::Reaction(r))) = body[8] else { panic!() };
            assert_eq!(r.body.as_ref().unwrap().body.as_str().trim(), "original_body();");
            assert!(std::ptr::eq(match body[8] { BodyItem::Original(OriginalBodyItem::Reactor(item)) => item, _ => panic!() }, &model.reactors[2].body[5]));
        });
    }

    #[test]
    fn deployment_body_preserves_connection_positions_and_ids() {
        check("reactor A { input i:int output o:int } deployment { instance a:A=A() instance b:A=A() a.o -> b.i instance [2] x:A=A() instance [2] y:A=A() x.o -> y.i }", |model| {
            let plan = elaborate(model).unwrap();
            let body = plan.deployment.as_ref().unwrap().body();
            assert_eq!(body.len(), 9);
            let BodyItem::Connection { source, unique_id } = body[2] else { panic!() };
            assert_eq!(unique_id, 0);
            assert_eq!(source.rhs.len(), 1);
            for index in [7, 8] {
                let BodyItem::Channel(c) = &body[index] else { panic!() };
                assert_eq!(c.unique_id, 1);
            }
            assert_eq!(model.deployment.as_ref().unwrap().body.len(), 6);
        });
    }

    #[test]
    fn model_driver_and_post_checks() {
        check(BANKS, |model| {
            let mut plan = elaborate(model).unwrap();
            assert_eq!(plan.reactors.len(), 2);
            let scope = plan.deployment.as_mut().unwrap();
            assert!(scope.validate().is_empty());
            let old = scope.instances[0].name.clone();
            scope.instances[0].name = scope.instances[1].name.clone();
            assert!(!scope.validate().is_empty());
            scope.instances[0].name = old;
            if let ExpandedConnection::Channels(channels) = &mut scope.connections[0] {
                channels[0].destination_instance = "missing".into();
            }
            assert!(scope
                .validate()
                .iter()
                .any(|e| e.message.contains("internal elaboration error")));
        });
    }

    #[test]
    fn catches_missing_members_and_channels() {
        check(BANKS, |model| {
            let mut plan = deployment(model).unwrap();
            plan.instances.pop();
            assert!(plan
                .validate()
                .iter()
                .any(|e| e.message.contains("member count")));
            let mut plan = deployment(model).unwrap();
            if let ExpandedConnection::Channels(channels) = &mut plan.connections[0] {
                channels.pop();
            }
            assert!(plan
                .validate()
                .iter()
                .any(|e| e.message.contains("channel count")));
        });
    }

    #[test]
    fn driver_checks_all_reaction_roles_and_reserves_names() {
        check("reactor A { output o:int input i:int } reactor Host(x_0:int=0) { instance [2] x:A=A() reaction(x.o) => x.o -> x.i {= =} }", |model| {
            let errors = elaborate(model).err().unwrap();
            assert_eq!(errors.len(), 3);
            assert!(errors.iter().all(|e| e.message.contains("reference to bank `x`")));
        });
        check(
            "reactor A {} reactor Host(x_0:int=0) { instance [1] x:A=A() }",
            |model| {
                let plan = elaborate(model).unwrap();
                assert_eq!(plan.reactors[1].instances[0].name, "x_0_1");
            },
        );
    }

    #[test]
    fn expands_members_and_channels_preserving_sources() {
        check(BANKS, |model| {
            let plan = deployment(model).unwrap();
            assert_eq!(
                plan.instances
                    .iter()
                    .map(|i| i.name.as_str())
                    .collect::<Vec<_>>(),
                ["x_0", "x_1", "x_2", "y_0", "y_1", "y_2"]
            );
            assert_eq!(plan.instances[2].member, Some(2));
            assert_eq!(plan.instances[0].source.assignments.len(), 1);
            assert!(std::ptr::eq(
                plan.instances[0].source,
                plan.instances[2].source
            ));
            assert_eq!(plan.instances[0].source.instance.span.as_str(), "x");
            let ExpandedConnection::Channels(channels) = &plan.connections[0] else {
                panic!()
            };
            assert_eq!(channels.len(), 3);
            for (i, channel) in channels.iter().enumerate() {
                assert_eq!(channel.source_instance, format!("x_{i}"));
                assert_eq!(channel.destination_instance, format!("y_{i}"));
                assert_eq!(channel.source_port.value, "out");
                assert_eq!(channel.destination_port.value, "inp");
                assert_eq!(channel.unique_id, 0);
                assert_eq!(
                    channel.source.after.as_ref().unwrap().span.as_str(),
                    "10 msec"
                );
            }
            assert_eq!(deployment(model).unwrap().instances[0].name, "x_0");
        });
    }

    #[test]
    fn reserves_later_names_and_keeps_scalar_connections() {
        check("reactor A { input i:int output o:int } deployment { instance [1] x:A=A() instance x_0:A=A() instance y:A=A() x_0.o -> y.i }", |model| {
            let plan = deployment(model).unwrap();
            assert_eq!(plan.instances[0].name, "x_0_1");
            assert_eq!(plan.instances[1].name, "x_0");
            assert_eq!(plan.instances[1].member, None);
            let ExpandedConnection::Unchanged(connection) = &plan.connections[0] else { panic!() };
            assert_eq!(connection.rhs.len(), 1);
        });
    }

    #[test]
    fn reactor_scope_reserves_non_instance_names() {
        check("reactor A { output o:int } reactor B { input i:int } reactor Host { state x_0:int=0; instance [2] x:A=A() instance [2] y:B=B() x.o -> y.i }", |model| {
            let body = &model.reactors[2].body;
            let instances: Vec<_> = body.iter().filter_map(|b| match b { ReactorBodyItem::Instantiation(i) => Some(i), _ => None }).collect();
            let connections: Vec<_> = body.iter().filter_map(|b| match b { ReactorBodyItem::Connection(c) => Some(c), _ => None }).collect();
            let plan = expand_scope(model, &instances, &connections, ["x_0"]).unwrap();
            assert_eq!(plan.instances[0].name, "x_0_1");
            let ExpandedConnection::Channels(channels) = &plan.connections[0] else { panic!() };
            assert_eq!(channels[0].source_instance, "x_0_1");
            assert_eq!(channels[1].source_instance, "x_1");
        });
    }

    #[test]
    fn rejects_out_of_scope_shapes() {
        for source in [
            BANKS.replace("[3] y", "[2] y"),
            BANKS.replace("[3] y", "y"),
            BANKS.replace("output out", "output [2] out"),
            BANKS.replace("[3] x", "[0] x"),
            BANKS.replace("[3] x", "[n] x"),
            BANKS.replace("[3] x", "[10001] x"),
        ] {
            check(&source, |model| {
                let errors = deployment(model)
                    .err()
                    .expect("must reject unsupported expansion");
                assert!(errors.iter().all(|e| e.is_error() && e.span.is_some()));
            });
        }
    }
}
