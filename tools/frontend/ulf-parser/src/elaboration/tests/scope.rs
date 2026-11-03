use super::*;

#[test]
fn unchanged_scalar_connections_and_forwarding_remain_valid() {
    check(
        "reactor C { input i:int output o:int }
           reactor Host { input i:int output o:int
             instance a:C=C() instance b:C=C()
             i -> a.i a.o -> b.i b.o -> o }",
        |model| {
            let plan = elaborate(model).unwrap();
            let ids: Vec<_> = plan.reactors[1]
                .body
                .iter()
                .filter_map(|item| match item {
                    BodyItem::Connection { unique_id, .. } => Some(*unique_id),
                    _ => None,
                })
                .collect();
            assert_eq!(ids, [0, 1, 2]);
            assert_eq!(plan.reactors[1].channels().count(), 0);
        },
    );
}

#[test]
fn expanded_body_preserves_state_and_parameter_visibility() {
    check("reactor A(p:int=0) { output o:int } reactor B { input i:int } reactor Host { state n:int=42; instance [2] x:A=A(p=n) timer t(0,1sec) instance [2] y:B=B() x.o -> y.i reaction(t) {= original_body(); =} }", |model| {
        let plan = elaborate(model).unwrap();
        assert!(std::ptr::eq(plan.source, model));
        let body = &plan.reactors[2].body;
        assert_eq!(body.len(), 9);
        assert!(matches!(body[0], BodyItem::Original(ReactorBodyItem::StateVar(_))));
        for (index, name) in [(1, "x_0"), (2, "x_1"), (4, "y_0"), (5, "y_1")] {
            let BodyItem::Instance(i) = &body[index] else { panic!() };
            assert_eq!(i.name, name);
        }
        let BodyItem::Instance(i) = &body[1] else { panic!() };
        assert!(matches!(&i.source.assignments[0].initializer.expr, Expression::ParamRef(p) if p.name.value == "n"));
        assert!(matches!(body[3], BodyItem::Original(ReactorBodyItem::Timer(_))));
        for index in [6, 7] { assert!(matches!(body[index], BodyItem::Channel(_))); }
        let BodyItem::Original(item) = body[8] else { panic!() };
        let ReactorBodyItem::Reaction(r) = item else { panic!() };
        assert_eq!(r.body.as_ref().unwrap().body.as_str().trim(), "original_body();");
        assert!(std::ptr::eq(item, &model.reactors[2].body[5]));
    });
}

#[test]
fn deployment_body_preserves_connection_positions_and_ids() {
    check("reactor A { input i:int output o:int } deployment { instance a:A=A() instance b:A=A() a.o -> b.i instance [2] x:A=A() instance [2] y:A=A() x.o -> y.i }", |model| {
        let plan = elaborate(model).unwrap();
        let body = &plan.deployment.as_ref().unwrap().body;
        assert_eq!(body.len(), 9);
        let BodyItem::Connection { source, unique_id } = &body[2] else { panic!() };
        assert_eq!(*unique_id, 0);
        assert_eq!(source.rhs.len(), 1);
        for index in [7, 8] {
            let BodyItem::Channel(c) = &body[index] else { panic!() };
            assert_eq!(c.unique_id, 1);
        }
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
            assert_eq!(names(&plan.reactors[1]), ["x_0_1"]);
        },
    );
}

#[test]
fn reserves_later_names_and_keeps_scalar_connections() {
    check("reactor A { input i:int output o:int } deployment { instance [1] x:A=A() instance x_0:A=A() instance y:A=A() x_0.o -> y.i }", |model| {
        let plan = deployment(model).unwrap();
        assert_eq!(names(&plan), ["x_0_1", "x_0", "y"]);
        assert_eq!(plan.instances().nth(1).unwrap().member, None);
        assert!(matches!(plan.body[3], BodyItem::Connection { .. }));
    });
}

#[test]
fn reactor_scope_reserves_non_instance_names() {
    check("reactor A { output o:int } reactor B { input i:int } reactor Host { state x_0:int=0; instance [2] x:A=A() instance [2] y:B=B() x.o -> y.i }", |model| {
        let plan = elaborate(model).unwrap();
        let scope = &plan.reactors[2];
        assert_eq!(names(scope), ["x_0_1", "x_1", "y_0", "y_1"]);
        let sources: Vec<_> = scope.channels().map(|c| c.from.instance.as_str()).collect();
        assert_eq!(sources, ["x_0_1", "x_1"]);
    });
}
