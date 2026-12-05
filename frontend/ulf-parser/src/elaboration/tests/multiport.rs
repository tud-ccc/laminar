use super::*;

#[test]
fn limits_multiport_expansion_before_allocation() {
    for parent in ["deployment", "reactor Host"] {
        for width in [10_000u64, 10_001, i64::MAX as u64] {
            let source = format!(
                "reactor A {{ output [{width}] out:int }}
                 reactor B {{ input [{width}] inp:int }}
                 {parent} {{ instance x:A=A() instance y:B=B() x.out -> y.inp }}"
            );
            check(&source, |model| {
                if width == 10_000 {
                    let plan = elaborate(model).unwrap();
                    let scope = if parent == "deployment" {
                        plan.deployment.as_ref().unwrap()
                    } else {
                        &plan.reactors[2]
                    };
                    assert_eq!(scope.channels().count(), 10_000);
                    for (index, channel) in scope.channels().enumerate() {
                        assert_eq!(channel.from.channel, index as u64);
                        assert_eq!(channel.to.channel, index as u64);
                    }
                } else {
                    let errors = elaborate(model).err().expect("must reject excessive width");
                    assert_eq!(errors.len(), 1);
                    assert_eq!(errors[0].message,
                        "multiport connection expansion exceeds the limit of 10000 channel connections");
                }
            });
        }
    }
}

#[test]
fn expands_bank_multiports_by_member_then_channel() {
    let source = BANKS
        .replace("output out", "output [2] out")
        .replace("input inp", "input [2] inp");
    check(&source, |model| {
        let plan = elaborate(model).unwrap();
        let scope = plan.deployment.as_ref().unwrap();
        assert_eq!(scope.instances().count(), 6);
        assert_eq!(
            pairs(scope),
            (0..6u64)
                .map(|n| (
                    format!("x_{}", n / 2),
                    format!("y_{}", n / 2),
                    n % 2,
                    n % 2,
                    0
                ))
                .collect::<Vec<_>>()
        );
    });
}

#[test]
fn expands_multiports_before_emission() {
    for width in [1, 2, 3] {
        for parent in ["deployment", "reactor Host"] {
            let source = format!(
                "reactor A {{ output scalar:int output [{width}] out:int }}
                 reactor B {{ input scalar:int input [{width}] inp:int }}
                 {parent} {{ instance x:A=A() instance y:B=B()
                   x.scalar -> y.scalar
                   x.out -> y.inp after 10 msec
                   x.out -> y.inp after 20 msec }}"
            );
            check(&source, |model| {
                let plan = elaborate(model).unwrap();
                let scope = if parent == "deployment" {
                    plan.deployment.as_ref().unwrap()
                } else {
                    &plan.reactors[2]
                };
                assert_eq!(names(scope), ["x", "y"]);
                assert!(scope.instances().all(|i| i.member.is_none()));
                let body = &scope.body;
                assert_eq!(body.len(), 3 + 2 * width);
                assert!(matches!(body[2], BodyItem::Connection { unique_id: 0, .. }));
                assert_eq!(
                    pairs(scope),
                    (1..=2)
                        .flat_map(|group| {
                            (0..width as u64).map(move |n| ("x".into(), "y".into(), n, n, group))
                        })
                        .collect::<Vec<_>>()
                );
                for channel in scope.channels() {
                    assert_eq!((channel.from.port, channel.to.port), (1, 1));
                    assert_eq!(channel.member, None);
                    assert_eq!(
                        channel.source.after.as_ref().unwrap().span.as_str(),
                        if channel.unique_id == 1 {
                            "10 msec"
                        } else {
                            "20 msec"
                        },
                    );
                }
            });
        }
    }
}

#[test]
fn width_one_multiports_are_expanded() {
    for (output, input) in [("[1]", ""), ("", "[1]"), ("[1]", "[1]")] {
        let source = format!(
            "reactor A {{ output {output} out:int }} reactor B {{ input {input} inp:int }}
             deployment {{ instance x:A=A() instance y:B=B() x.out -> y.inp }}"
        );
        check(&source, |model| {
            let scope = deployment(model).unwrap();
            assert_eq!(pairs(&scope), [("x".into(), "y".into(), 0, 0, 0)]);
        });
    }
}
