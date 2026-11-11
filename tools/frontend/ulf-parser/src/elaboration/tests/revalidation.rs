use super::*;
use crate::validation::emission_checks::validate_elaborated;

fn validated(source: &str, inspect: impl FnOnce(&mut ElaboratedModel<'_, '_>)) {
    let model = crate::ULFParser::parse_source(source, "revalidation.ulf").unwrap();
    let mut expanded = elaborate(&model).unwrap();
    assert!(validate_elaborated(&expanded).is_empty());
    inspect(&mut expanded);
}

#[test]
fn duplicate_generated_names_in_deployment() {
    validated(
        "reactor R {} deployment { instance [2] x:R=R() }",
        |expanded| {
            let body = &mut expanded.deployment.as_mut().unwrap().body;
            let BodyItem::Instance(second) = &mut body[1] else {
                panic!()
            };
            second.name = "x_0".into();
            let span = second.source.instance.span;
            let errors = validate_elaborated(expanded);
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
            let instance = expanded.reactors[1].body.iter_mut().filter_map(|item| {
                if let BodyItem::Instance(i) = item { Some(i) } else { None }
            }).nth(1).unwrap();
            instance.name = name.into();
            let span = instance.source.instance.span;
            let errors = validate_elaborated(expanded);
            assert_eq!(errors.len(), 1, "{name}: {errors:?}");
            assert_eq!(errors[0].message, format!("bank `x` generates member `{name}`, which is already declared"));
            assert_eq!(errors[0].span, Some((span.start(), span.end())));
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
            let errors = validate_elaborated(expanded);
            assert_eq!(errors.len(), 2);
            assert!(errors[0]
                .message
                .starts_with("elaboration produced invalid instance `x_0`:"));
            assert!(errors[1]
                .message
                .starts_with("elaboration produced invalid instance `x_1`:"));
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
        let errors = validate_elaborated(&expanded);
        assert!(errors.is_empty(), "{}: {errors:?}", path.display());
        count += 1;
    }
    assert!(count > 0, "empty corpus");
    println!("Revalidated {count} successful inputs with zero diagnostics");
}

const CHANNELS: &str = "reactor A { output [2] out:int output [2] other:int } reactor B { input [2] inp:int } reactor C { input [3] inp:bool } deployment { instance [2] x:A=A() instance [2] y:B=B() instance [2] z:C=C() x.out -> y.inp x.out -> y.inp }";

#[test]
fn revalidation_rejects_corrupted_channel_endpoints() {
    for (case, message) in [
        (0, "instance `absent` is not visible"),
        (1, "output port index 99 is out of bounds"),
        (2, "input port index 99 is out of bounds"),
        (3, "channel index 2 is out of bounds"),
        (4, "channel index 2 is out of bounds"),
        (5, "pair-wise member/channel indices"),
        (6, "pair-wise member/channel indices"),
        (7, "endpoint port widths differ"),
        (8, "endpoint payload types differ"),
        (9, "endpoint does not match its source declaration"),
        (10, "pair-wise member/channel indices"),
    ] {
        validated(CHANNELS, |expanded| {
            let c = expanded
                .deployment
                .as_mut()
                .unwrap()
                .body
                .iter_mut()
                .find_map(|b| match b {
                    BodyItem::Channel(c) => Some(c),
                    _ => None,
                })
                .unwrap();
            match case {
                0 => c.from.instance = "absent".into(),
                1 => c.from.port = 99,
                2 => c.to.port = 99,
                3 => c.from.channel = 2,
                4 => c.to.channel = 2,
                5 => c.to.instance = "y_1".into(),
                6 => c.to.channel = 1,
                7 | 8 => c.to.instance = "z_0".into(),
                9 => c.from.port = 1,
                10 => c.member = Some(1),
                _ => unreachable!(),
            }
            let errors = validate_elaborated(expanded);
            assert!(
                errors.iter().any(|e| e.message.contains(message)),
                "case {case}: {errors:?}"
            );
            assert!(errors
                .iter()
                .all(|e| e.message.starts_with("elaboration produced") && e.span.is_some()));
        });
    }
}

#[test]
fn revalidation_checks_connection_groups_and_completeness() {
    for case in 0..6 {
        validated(CHANNELS, |expanded| {
            let body = &mut expanded.deployment.as_mut().unwrap().body;
            let first = body
                .iter()
                .position(|b| matches!(b, BodyItem::Channel(_)))
                .unwrap();
            match case {
                0 => {
                    if let BodyItem::Channel(c) = &mut body[first] {
                        c.unique_id = 1;
                    }
                }
                1 => {
                    if let BodyItem::Channel(c) = &mut body[first + 4] {
                        c.unique_id = 3;
                    }
                }
                2 => {
                    body.remove(first + 3);
                }
                3 => {
                    body.retain(|b| !matches!(b, BodyItem::Channel(c) if c.unique_id == 1));
                }
                4 => body.swap(first, first + 1),
                5 => body.swap(first + 3, first + 4),
                _ => unreachable!(),
            }
            let errors = validate_elaborated(expanded);
            assert!(!errors.is_empty(), "corruption {case} was not detected");
        });
    }
}

#[test]
fn revalidation_checks_scalar_connections_against_effective_names() {
    validated("reactor A { output out:int } reactor B { input inp:int } deployment { instance x:A=A() instance y:B=B() x.out -> y.inp }", |expanded| {
        let body = &mut expanded.deployment.as_mut().unwrap().body;
        if let BodyItem::Instance(i) = &mut body[0] { i.name = "renamed".into(); }
        let errors = validate_elaborated(expanded);
        assert!(errors.iter().any(|e| e.message.contains("reactor instance") && e.message.contains("x")), "{errors:?}");
    });
}

#[test]
fn revalidation_requires_endpoints_to_precede_connections() {
    validated(CHANNELS, |expanded| {
        let body = &mut expanded.deployment.as_mut().unwrap().body;
        let first = body
            .iter()
            .position(|b| matches!(b, BodyItem::Channel(_)))
            .unwrap();
        let channel = body.remove(first);
        body.insert(0, channel);
        let errors = validate_elaborated(expanded);
        assert!(
            errors.iter().any(|e| e.message.contains("is not visible")),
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

#[test]
fn revalidation_checks_forwarding_shapes_after_instance_resolution() {
    validated("reactor R { input inp:int } reactor Bad { input [2] inp:bool } reactor Host { input inp:int instance x:R=R() instance b:Bad=Bad() inp -> x.inp }", |expanded| {
        let body = &mut expanded.reactors[2].body;
        let replacement = body.iter().find_map(|b| match b {
            BodyItem::Instance(i) if i.name == "b" => Some(i.source), _ => None,
        }).unwrap();
        for b in body {
            if let BodyItem::Instance(i) = b {
                if i.name == "x" { i.source = replacement; }
            }
        }
        let errors = validate_elaborated(expanded);
        assert!(errors.iter().any(|e| e.message.contains("forwarding endpoint widths differ")), "{errors:?}");
        assert!(errors.iter().any(|e| e.message.contains("forwarding endpoint payload types differ")), "{errors:?}");
    });
}

#[test]
fn revalidation_checks_scalar_group_ids() {
    validated("reactor A { output out:int } reactor B { input inp:int } deployment { instance x:A=A() instance y:B=B() x.out -> y.inp }", |expanded| {
        for item in &mut expanded.deployment.as_mut().unwrap().body {
            if let BodyItem::Connection { unique_id, .. } = item { *unique_id = 1; }
        }
        let errors = validate_elaborated(expanded);
        assert!(errors.iter().any(|e| e.message.contains("group ID 1")), "{errors:?}");
    });
}

#[test]
fn revalidation_reuses_forwarding_rules_in_both_directions() {
    validated("reactor R { input inp:int output out:int } reactor Bad { input [2] inp:bool output [2] out:bool } reactor Host { input p:int output q:int instance x:R=R() instance b:Bad=Bad() p -> x.inp x.out -> q }", |expanded| {
        let body = &mut expanded.reactors[2].body;
        let replacement = body.iter().find_map(|b| match b {
            BodyItem::Instance(i) if i.name == "b" => Some(i.source), _ => None,
        }).unwrap();
        for b in body {
            if let BodyItem::Instance(i) = b {
                if i.name == "x" { i.source = replacement; }
            }
        }
        let errors = validate_elaborated(expanded);
        assert_eq!(errors.len(), 4, "{errors:?}");
        assert!(errors.iter().all(|e| e.message.starts_with("elaboration produced invalid connection:") && e.span.is_some()));
        for name in ["x.inp", "x.out", "p", "q"] {
            assert!(errors.iter().any(|e| e.message.contains(&format!("`{name}`"))), "{errors:?}");
        }
    });
}
