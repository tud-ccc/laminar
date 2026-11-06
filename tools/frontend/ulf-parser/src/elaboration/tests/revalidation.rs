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
                "elaboration produced duplicate instance `x_0`"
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
            assert_eq!(errors[0].message, format!("elaboration produced duplicate declaration `{name}`"));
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
