use super::*;

#[test]
fn expands_members_and_channels_preserving_sources() {
    check(BANKS, |model| {
        let plan = deployment(model).unwrap();
        assert_eq!(names(&plan), ["x_0", "x_1", "x_2", "y_0", "y_1", "y_2"]);
        let instances: Vec<_> = plan.instances().collect();
        assert_eq!(instances[2].member, Some(2));
        assert_eq!(instances[0].source.assignments.len(), 1);
        assert!(std::ptr::eq(instances[0].source, instances[2].source));
        assert_eq!(instances[0].source.instance.span.as_str(), "x");
        assert_eq!(
            pairs(&plan),
            (0..3)
                .map(|i| (format!("x_{i}"), format!("y_{i}"), 0, 0, 0))
                .collect::<Vec<_>>()
        );
        for (i, channel) in plan.channels().enumerate() {
            assert_eq!(channel.member, Some(i as u64));
            assert_eq!((channel.from.port, channel.to.port), (0, 0));
            assert_eq!(
                channel.source.after.as_ref().unwrap().span.as_str(),
                "10 msec"
            );
        }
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

#[test]
fn limits_bank_channel_product_before_allocation() {
    for (width, accepted) in [(5000, true), (5001, false), (i64::MAX as u64, false)] {
        let source = format!("reactor A {{ output [{width}] out:int }} reactor B {{ input [{width}] inp:int }} deployment {{ instance [2] x:A=A() instance [2] y:B=B() x.out -> y.inp }}");
        check(&source, |model| {
            let result = elaborate(model);
            assert_eq!(result.is_ok(), accepted);
            if let Err(errors) = result {
                assert_eq!(errors.len(), 1);
                assert!(errors[0].message.contains("limit of 10000"));
                assert!(errors[0].span.is_some());
            }
        });
    }
}
