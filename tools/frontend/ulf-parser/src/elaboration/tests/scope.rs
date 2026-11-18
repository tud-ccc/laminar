use super::*;

#[test]
fn unchanged_scalar_connections_and_forwarding_are_cloned() {
    let source = "reactor C { input i:int output o:int }
           reactor Host { input i:int output o:int
             instance a:C=C() instance b:C=C()
             i -> a.i a.o -> b.i b.o -> o }";
    check(source, |model| {
        let expanded = elaborate(model).unwrap();
        assert_eq!(
            expanded.reactors[1].body.len(),
            model.reactors[1].body.len()
        );
    });
    let lines = connects(source);
    assert_eq!(lines.len(), 3);
    assert!(lines.iter().all(|l| attribute(l, "unique_id").is_none()));
}

#[test]
fn expanded_body_preserves_order_state_and_parameters() {
    check("reactor A(p:int=0) { output o:int } reactor B { input i:int } reactor Host { state n:int=42; instance [2] x:A=A(p=n) timer t(0,1sec) instance [2] y:B=B() x.o -> y.i reaction(t) {= original_body(); =} }", |model| {
        let expanded = elaborate(model).unwrap();
        let host = &expanded.reactors[2];
        assert_eq!(reactor_names(host), ["x_0", "x_1", "y_0", "y_1"]);
        let body = &host.body;
        assert_eq!(body.len(), 9);
        assert!(matches!(body[0], ReactorBodyItem::StateVar(_)));
        assert!(matches!(body[3], ReactorBodyItem::Timer(_)));
        for index in [6, 7] {
            assert!(matches!(body[index], ReactorBodyItem::Connection(_)));
        }
        let ReactorBodyItem::Instantiation(x_0) = &body[1] else { panic!() };
        assert!(matches!(&x_0.assignments[0].initializer.expr, Expression::ParamRef(p) if p.name.value == "n"));
        let ReactorBodyItem::Reaction(r) = &body[8] else { panic!() };
        assert_eq!(r.body.as_ref().unwrap().body.as_str().trim(), "original_body();");
    });
}

#[test]
fn deployment_body_preserves_connection_positions() {
    let source = "reactor A { input i:int output o:int } deployment { instance a:A=A() instance b:A=A() a.o -> b.i instance [2] x:A=A() instance [2] y:A=A() x.o -> y.i }";
    check(source, |model| {
        let expanded = deployment(model).unwrap();
        assert_eq!(expanded.body.len(), 9);
        assert!(matches!(
            expanded.body[2],
            DeploymentBodyItem::Connection(_)
        ));
        assert_eq!(
            links(&expanded)[1..],
            [
                ("x_0.o".into(), "y_0.i".into()),
                ("x_1.o".into(), "y_1.i".into())
            ]
        );
    });
    assert_eq!(connects(source).len(), 3);
}

#[test]
fn reaction_references_to_banks_get_the_scalar_role_checks() {
    // Valid roles pass; a bank port in the wrong role fails as for a scalar.
    check("reactor A { output o:int input i:int } reactor Host { instance [2] x:A=A() reaction(x.o) => x.o -> x.i {= =} }", |model| {
        let errors = crate::validation::validate(model);
        assert!(errors.is_empty(), "{errors:?}");
    });
    check("reactor A { output o:int input i:int } reactor Host { instance [2] x:A=A() reaction(x.i) -> x.o {= =} }", |model| {
        let errors = crate::validation::validate(model);
        let messages: Vec<_> = errors.iter().map(|e| e.message.as_str()).collect();
        assert_eq!(messages.len(), 2, "{messages:?}");
        assert!(messages[0].contains("output port") && messages[0].contains("`i`"), "{messages:?}");
        assert!(messages[1].contains("input port") && messages[1].contains("`o`"), "{messages:?}");
    });
}

fn clash(source: &str, member: &str) {
    check(source, |model| {
        let errors = elaborate(model).err().unwrap();
        assert_eq!(errors.len(), 1, "{errors:?}");
        assert!(errors[0]
            .message
            .contains(&format!("generates member `{member}`")));
        assert!(errors[0]
            .help
            .as_deref()
            .unwrap()
            .contains("rename the bank"));
    });
}

#[test]
fn generated_names_that_clash_are_reported() {
    clash(
        "reactor A {} reactor Host(x_0:int=0) { instance [1] x:A=A() }",
        "x_0",
    );
    clash("reactor A { input i:int output o:int } deployment { instance [1] x:A=A() instance x_0:A=A() instance y:A=A() x_0.o -> y.i }", "x_0");
    clash("reactor A { input i:int output o:int } deployment { instance x_0:A=A() instance [1] x:A=A() }", "x_0");
    clash("reactor A { output o:int } reactor B { input i:int } reactor Host { state x_0:int=0; instance [2] x:A=A() instance [2] y:B=B() x.o -> y.i }", "x_0");
    clash(
        "reactor A {} reactor Host { instance [2] x:A=A() timer x_1(0, 1 sec) }",
        "x_1",
    );
}

#[test]
fn scalar_connections_stay_unexpanded() {
    check("reactor A { input i:int output o:int } deployment { instance x_0:A=A() instance y:A=A() x_0.o -> y.i }", |model| {
        let expanded = deployment(model).unwrap();
        assert_eq!(names(&expanded), ["x_0", "y"]);
        assert_eq!(links(&expanded), [("x_0.o".into(), "y.i".into())]);
        let DeploymentBodyItem::Instantiation(x_0) = &expanded.body[0] else { panic!() };
        assert!(!x_0.instance.is_generated());
    });
}
