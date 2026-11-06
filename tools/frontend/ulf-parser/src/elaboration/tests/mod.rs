use super::*;
use from_pest::FromPest;
use pest::Parser;

fn check(source: &str, inspect: impl FnOnce(&Model<'_>)) {
    let mut pairs = crate::LfParser::parse(crate::Rule::model, source).unwrap();
    let model = Model::from_pest(&mut pairs).unwrap();
    inspect(&model);
}

fn deployment<'a, 'src>(model: &'a Model<'src>) -> Result<Scope<'a, 'src>, Vec<ValidationError>> {
    let items: Vec<_> = model
        .deployment
        .as_ref()
        .unwrap()
        .body
        .iter()
        .map(|item| match item {
            DeploymentBodyItem::Instantiation(i) => SourceItem::Instance(i),
            DeploymentBodyItem::Connection(c) => SourceItem::Connection(c),
        })
        .collect();
    expand_scope(model, &items, [])
}

fn names<'s>(scope: &'s Scope<'_, '_>) -> Vec<&'s str> {
    scope.instances().map(|i| i.name.as_str()).collect()
}

/// (source instance, destination instance, source channel, destination channel, group)
fn pairs(scope: &Scope<'_, '_>) -> Vec<(String, String, u64, u64, usize)> {
    scope
        .channels()
        .map(|c| {
            (
                c.from.instance.clone(),
                c.to.instance.clone(),
                c.from.channel,
                c.to.channel,
                c.unique_id,
            )
        })
        .collect()
}

const BANKS: &str = "reactor A(p:int=32) { output out:int } reactor B { input inp:int } deployment { instance [3] x:A=A(p=42) instance [3] y:B=B() x.out -> y.inp after 10 msec }";

mod bank;
mod multiport;
mod scope;

mod revalidation;
