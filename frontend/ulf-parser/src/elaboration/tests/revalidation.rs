//! The validation after elaboration runs the same rules as before. Corrupting an
//! elaborated AST by hand shows that those rules also catch elaboration bugs.
use super::*;
use crate::validation::validate;
use std::borrow::Cow;

fn validated(source: &str, inspect: impl FnOnce(&mut Model<'_>)) {
    let model = crate::ULFParser::parse_source(source, "revalidation.ulf").unwrap();
    let mut expanded = elaborate(&model).unwrap();
    assert!(validate(&expanded).is_empty());
    inspect(&mut expanded);
}

fn instance<'m, 'src>(
    body: &'m mut [DeploymentBodyItem<'src>],
    name: &str,
) -> &'m mut Instantiation<'src> {
    body.iter_mut()
        .find_map(|b| match b {
            DeploymentBodyItem::Instantiation(i) if i.instance.value == name => Some(i),
            _ => None,
        })
        .unwrap()
}

fn first_connection<'m, 'src>(
    body: &'m mut [DeploymentBodyItem<'src>],
) -> &'m mut Connection<'src> {
    body.iter_mut()
        .find_map(|b| match b {
            DeploymentBodyItem::Connection(c) => Some(c),
            _ => None,
        })
        .unwrap()
}

fn rename(id: &mut Identifier<'_>, name: &str) {
    id.value = Cow::Owned(name.to_owned());
}

#[test]
fn duplicate_generated_names_in_deployment() {
    validated(
        "reactor R {} deployment { instance [2] x:R=R() }",
        |expanded| {
            let body = &mut expanded.deployment.as_mut().unwrap().body;
            let second = instance(body, "x_1");
            rename(&mut second.instance, "x_0");
            let span = second.instance.span;
            let errors = validate(expanded);
            assert_eq!(errors.len(), 1);
            assert_eq!(
                errors[0].message,
                "bank `x` generates member `x_0`, which is already declared"
            );
            assert_eq!(errors[0].span, Some((span.start(), span.end())));
        },
    );
}

#[test]
fn generated_names_conflict_with_reactor_declarations() {
    for name in ["x_0", "p", "input_port", "before", "later"] {
        validated("reactor R(p:int=0) {} reactor Host(p:int=1) { input input_port:int state before:int=p; instance [2] x:R=R(p=before) state later:int=2; }", |expanded| {
            let member = expanded.reactors[1].body.iter_mut().filter_map(|item| {
                if let ReactorBodyItem::Instantiation(i) = item { Some(i) } else { None }
            }).nth(1).unwrap();
            rename(&mut member.instance, name);
            let errors = validate(expanded);
            assert_eq!(errors.len(), 1, "{name}: {errors:?}");
            assert_eq!(errors[0].message, format!("bank `x` generates member `{name}`, which is already declared"));
            assert!(errors[0].span.is_some());
        });
    }
}

#[test]
fn revalidation_preserves_parameter_and_state_visibility() {
    validated("reactor R(p:int) {} reactor Host(p:int=1) { instance [2] a:R=R(p=p) state n:int=p; instance [2] b:R=R(p=n) }", |_| {});
}

#[test]
fn revalidation_reports_missing_initializer_reference() {
    validated(
        "reactor R(p:int) {} reactor Host { state n:int=1; instance [2] x:R=R(p=n) }",
        |expanded| {
            expanded.reactors[1].body.remove(0);
            let errors = validate(expanded);
            assert_eq!(errors.len(), 2, "{errors:?}");
            assert!(errors.iter().all(|e| e.message.contains("`n`")));
        },
    );
}

/// Run explicitly with a directory containing the successful CLI corpus.
#[test]
#[ignore = "requires RFLOW_REVALIDATION_CORPUS with successful .ulf inputs"]
fn successful_cli_corpus_has_no_revalidation_diagnostics() {
    let directory = std::env::var("RFLOW_REVALIDATION_CORPUS").unwrap();
    let mut count = 0;
    for entry in std::fs::read_dir(directory).unwrap() {
        let path = entry.unwrap().path();
        if path.extension().and_then(|s| s.to_str()) != Some("ulf") {
            continue;
        }
        let source = std::fs::read_to_string(&path).unwrap();
        let model = crate::ULFParser::parse_source(&source, &path.display().to_string()).unwrap();
        let expanded = elaborate(&model).unwrap();
        let errors = validate(&expanded);
        assert!(errors.is_empty(), "{}: {errors:?}", path.display());
        count += 1;
    }
    assert!(count > 0, "empty corpus");
    println!("Revalidated {count} successful inputs with zero diagnostics");
}

const CHANNELS: &str = "reactor A { output [2] out:int output [2] other:int } reactor B { input [2] inp:int } reactor C { input [3] inp:bool } deployment { instance [2] x:A=A() instance [2] y:B=B() instance [2] z:C=C() x.out -> y.inp x.out -> y.inp }";

#[test]
fn revalidation_rejects_corrupted_connection_endpoints() {
    for (case, message) in [
        (0, "reactor instance `absent`"),
        (1, "output port `missing`"),
        (2, "input port `missing`"),
        (3, "connection type mismatch"),
        (4, "width mismatch"),
    ] {
        validated(CHANNELS, |expanded| {
            let c = first_connection(&mut expanded.deployment.as_mut().unwrap().body);
            let (VarRef::Dotted(from), VarRef::Dotted(to)) = (&mut c.lhs.ports[0], &mut c.rhs[0])
            else {
                panic!()
            };
            match case {
                0 => rename(&mut from.container, "absent"),
                1 => rename(&mut from.variable, "missing"),
                2 => rename(&mut to.variable, "missing"),
                3 | 4 => rename(&mut to.container, "z_0"),
                _ => unreachable!(),
            }
            let errors = validate(expanded);
            assert!(
                errors.iter().any(|e| e.message.contains(message)),
                "case {case}: {errors:?}"
            );
            assert!(errors.iter().all(|e| e.span.is_some()));
        });
    }
}

#[test]
fn revalidation_requires_endpoints_to_precede_connections() {
    validated(CHANNELS, |expanded| {
        let body = &mut expanded.deployment.as_mut().unwrap().body;
        let first = body
            .iter()
            .position(|b| matches!(b, DeploymentBodyItem::Connection(_)))
            .unwrap();
        let connection = body.remove(first);
        body.insert(0, connection);
        let errors = validate(expanded);
        assert!(
            errors
                .iter()
                .any(|e| e.message.contains("reactor instance `x_0`")),
            "{errors:?}"
        );
    });
}

#[test]
fn revalidation_rejects_a_member_retargeted_to_another_reactor() {
    validated(BANKS, |expanded| {
        let body = &mut expanded.deployment.as_mut().unwrap().body;
        let x_0 = instance(body, "x_0");
        rename(&mut x_0.reactor, "B");
        rename(&mut x_0.constructor, "B");
        let errors = validate(expanded);
        assert!(
            errors
                .iter()
                .any(|e| e.message.contains("output port `out`")),
            "{errors:?}"
        );
    });
}

#[test]
fn revalidation_accepts_scalar_multiport_width_one_and_forwarding() {
    for source in [
        "reactor A { output [1] out:int } reactor B { input [1] inp:int } deployment { instance x:A=A() instance y:B=B() x.out -> y.inp }",
        "reactor R { input inp:int output out:int } reactor Host { input inp:int output out:int instance x:R=R() inp -> x.inp x.out -> out }",
    ] { validated(source, |_| {}); }
}

/// Replace the reactor of child `x` in `Host` with `Bad`.
fn retarget(expanded: &mut Model<'_>) {
    for item in &mut expanded.reactors[2].body {
        if let ReactorBodyItem::Instantiation(i) = item {
            if i.instance.value == "x" {
                rename(&mut i.reactor, "Bad");
                rename(&mut i.constructor, "Bad");
            }
        }
    }
}

#[test]
fn revalidation_checks_forwarding_shapes_after_instance_resolution() {
    validated("reactor R { input inp:int } reactor Bad { input [2] inp:bool } reactor Host { input inp:int instance x:R=R() inp -> x.inp }", |expanded| {
        retarget(expanded);
        let errors = validate(expanded);
        assert!(errors.iter().any(|e| e.message.contains("forwarding endpoint widths differ")), "{errors:?}");
        assert!(errors.iter().any(|e| e.message.contains("forwarding endpoint payload types differ")), "{errors:?}");
    });
}

#[test]
fn revalidation_reuses_forwarding_rules_in_both_directions() {
    validated("reactor R { input inp:int output out:int } reactor Bad { input [2] inp:bool output [2] out:bool } reactor Host { input p:int output q:int instance x:R=R() p -> x.inp x.out -> q }", |expanded| {
        retarget(expanded);
        let errors = validate(expanded);
        assert_eq!(errors.len(), 4, "{errors:?}");
        assert!(errors.iter().all(|e| e.span.is_some()));
        for name in ["x.inp", "x.out", "p", "q"] {
            assert!(errors.iter().any(|e| e.message.contains(&format!("`{name}`"))), "{errors:?}");
        }
    });
}
