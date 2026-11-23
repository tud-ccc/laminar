use super::*;
use from_pest::FromPest;
use pest::Parser;

fn check(source: &str, inspect: impl FnOnce(&Model<'_>)) {
    let mut pairs = crate::LfParser::parse(crate::Rule::model, source).unwrap();
    let model = Model::from_pest(&mut pairs).unwrap();
    inspect(&model);
}

/// The elaborated deployment, without the following validation.
fn deployment<'src>(model: &Model<'src>) -> Elaborated<Deployment<'src>> {
    model
        .deployment
        .as_ref()
        .unwrap()
        .elaborate(&mut ElabContext::new(model))
}

fn names(deployment: &Deployment<'_>) -> Vec<String> {
    deployment
        .body
        .iter()
        .filter_map(|item| match item {
            DeploymentBodyItem::Instantiation(i) => Some(i.instance.value.to_string()),
            DeploymentBodyItem::Connection(_) => None,
        })
        .collect()
}

fn reactor_names(reactor: &Reactor<'_>) -> Vec<String> {
    reactor
        .body
        .iter()
        .filter_map(|item| match item {
            ReactorBodyItem::Instantiation(i) => Some(i.instance.value.to_string()),
            _ => None,
        })
        .collect()
}

fn endpoint(v: &VarRef<'_>) -> String {
    match v {
        VarRef::Dotted(d) => format!("{}.{}", d.container.value, d.variable.value),
        VarRef::Simple(s) => s.name.value.to_string(),
        VarRef::Interleaved(i) => i.variable.value.to_string(),
    }
}

/// (source endpoint, destination endpoint) of every connection, in order.
fn links(deployment: &Deployment<'_>) -> Vec<(String, String)> {
    deployment
        .body
        .iter()
        .filter_map(|item| match item {
            DeploymentBodyItem::Connection(c) => {
                Some((endpoint(&c.lhs.ports[0]), endpoint(&c.rhs[0])))
            }
            DeploymentBodyItem::Instantiation(_) => None,
        })
        .collect()
}

/// The `rflow.connect` and `rflow.port_forward` lines of the full pipeline.
fn connects(source: &str) -> Vec<String> {
    let model = crate::ULFParser::parse_source(source, "elaboration.ulf").unwrap();
    let expanded = crate::ULFParser::elaborate(&model, "elaboration.ulf", source).unwrap();
    crate::ULFParser::ast_to_mlir(&expanded)
        .unwrap()
        .lines()
        .filter(|l| l.contains("rflow.connect") || l.contains("rflow.port_forward"))
        .map(str::to_owned)
        .collect()
}

/// The value of an integer attribute on one emitted line.
fn attribute(line: &str, name: &str) -> Option<u64> {
    let attributes = &line[line.find('{')? + 1..];
    attributes
        .split(", ")
        .find_map(|a| a.strip_prefix(&format!("{name} = ")))?
        .split(' ')
        .next()?
        .parse()
        .ok()
}

const BANKS: &str = "reactor A(p:int=32) { output out:int } reactor B { input inp:int } deployment { instance [3] x:A=A(p=42) instance [3] y:B=B() x.out -> y.inp after 10 msec }";

mod bank;
mod multiport;
mod scope;

mod revalidation;
