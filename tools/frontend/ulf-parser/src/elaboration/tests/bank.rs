use super::*;

#[test]
fn expands_members_and_connections_preserving_sources() {
    check(BANKS, |model| {
        let expanded = deployment(model).unwrap();
        assert_eq!(names(&expanded), ["x_0", "x_1", "x_2", "y_0", "y_1", "y_2"]);
        let DeploymentBodyItem::Instantiation(x_2) = &expanded.body[2] else {
            panic!()
        };
        assert!(x_2.width.is_none());
        assert!(x_2.instance.is_generated());
        assert_eq!(x_2.instance.span.as_str(), "x");
        assert_eq!(x_2.assignments.len(), 1);
        assert_eq!(
            links(&expanded),
            (0..3)
                .map(|i| (format!("x_{i}.out"), format!("y_{i}.inp")))
                .collect::<Vec<_>>()
        );
        for item in &expanded.body[6..] {
            let DeploymentBodyItem::Connection(c) = item else {
                panic!()
            };
            assert_eq!(c.after.as_ref().unwrap().span.as_str(), "10 msec");
            let VarRef::Dotted(from) = &c.lhs.ports[0] else {
                panic!()
            };
            assert_eq!(from.container.span.as_str(), "x");
        }
    });
}

#[test]
fn elaborated_model_passes_the_same_validation() {
    check(BANKS, |model| {
        let expanded = elaborate(model).unwrap();
        assert!(is_elaborated(&expanded));
        assert!(!is_elaborated(model));
        assert!(crate::validation::validate(&expanded).is_empty());
    });
}

#[test]
fn bank_connections_are_ordinary_connections() {
    // Each member connection is emitted as if written by hand: no group ID.
    let lines = connects(BANKS);
    assert_eq!(lines.len(), 3);
    assert!(lines.iter().all(|l| attribute(l, "unique_id").is_none()));
    assert!(lines
        .iter()
        .all(|l| attribute(l, "source_port_index").is_none()));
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

#[test]
fn limits_bank_channel_product_before_allocation() {
    for (width, accepted) in [(5000, true), (5001, false), (i64::MAX as u64, false)] {
        let source = format!("reactor A {{ output [{width}] out:int }} reactor B {{ input [{width}] inp:int }} deployment {{ instance [2] x:A=A() instance [2] y:B=B() x.out -> y.inp }}");
        check(&source, |model| {
            let result = deployment(model);
            assert_eq!(result.is_ok(), accepted);
            if let Err(errors) = result {
                assert_eq!(errors.len(), 1);
                assert!(errors[0].message.contains("limit of 10000"));
                assert!(errors[0].span.is_some());
            }
        });
    }
}

#[test]
fn banks_need_one_round_and_elaboration_is_a_fixed_point() {
    check(BANKS, |model| {
        let (expanded, rounds) = elaborate_rounds(model).unwrap();
        assert_eq!(rounds, 1);
        let again = elaborate(&expanded).unwrap();
        let (first, second) = (
            expanded.deployment.as_ref().unwrap(),
            again.deployment.as_ref().unwrap(),
        );
        assert_eq!(names(first), names(second));
        assert_eq!(links(first), links(second));
    });
}

#[test]
fn members_are_named_by_one_rule() {
    check(BANKS, |model| {
        let expanded = deployment(model).unwrap();
        let expected: Vec<_> = ["x", "y"]
            .iter()
            .flat_map(|bank| (0..3).map(move |i| member_name(bank, i)))
            .collect();
        assert_eq!(names(&expanded), expected);
        assert_eq!(
            links(&expanded)[2],
            (
                format!("{}.out", member_name("x", 2)),
                format!("{}.inp", member_name("y", 2))
            )
        );
    });
}

#[test]
fn trace_shows_containers_walking_and_banks_expanding() {
    check(BANKS, |model| {
        let trace = elaborate_traced(model).unwrap().trace;
        let at = |text: &str| {
            trace
                .iter()
                .position(|l| l.contains(text))
                .unwrap_or_else(|| panic!("{text} missing in {trace:#?}"))
        };
        let order = [
            at("round 1"),
            at("Model::elaborate"),
            at("phase 1: collect replacements"),
            at("deployment: x -> x_0, x_1, x_2"),
            at("deployment: y -> y_0, y_1, y_2"),
            at("phase 2: rebuild bodies, rewriting references"),
            at("Deployment::elaborate  (container, 3 body items)"),
            at("instance [3] x: A  -> EXPANDED into x_0, x_1, x_2"),
            at("x.out -> y.inp after 10 msec  -> REPLACED by 3 connections"),
            at("validate(): 0 error(s)"),
            at("is_elaborated(): true"),
        ];
        assert!(order.windows(2).all(|w| w[0] < w[1]), "{trace:#?}");
        // Children are indented one level below their container.
        let depth = |i: usize| trace[i].len() - trace[i].trim_start().len();
        assert_eq!(depth(order[7]), depth(order[6]) + 2);
    });
}

#[test]
fn phase_one_covers_every_body_before_any_is_rebuilt() {
    // The replacements of all bodies are known before the first body is
    // rebuilt, whatever the order of the reactors in the file.
    let source = "reactor Host { instance [2] a:A=A() instance [2] b:B=B() a.out -> b.inp }
                  reactor A { output out:int } reactor B { input inp:int }
                  deployment { instance [2] h:Host=Host() }";
    check(source, |model| {
        let trace = elaborate_traced(model).unwrap().trace;
        let at = |text: &str| {
            trace
                .iter()
                .position(|l| l.contains(text))
                .unwrap_or_else(|| panic!("{text} missing in {trace:#?}"))
        };
        let table = [
            at("Host: a -> a_0, a_1"),
            at("Host: b -> b_0, b_1"),
            at("deployment: h -> h_0, h_1"),
        ];
        let rebuilt = at("Reactor Host::elaborate");
        assert!(table.iter().all(|&line| line < rebuilt), "{trace:#?}");
        let expanded = elaborate(model).unwrap();
        assert_eq!(
            reactor_names(&expanded.reactors[0]),
            ["a_0", "a_1", "b_0", "b_1"]
        );
        assert_eq!(names(expanded.deployment.as_ref().unwrap()), ["h_0", "h_1"]);
    });
}
