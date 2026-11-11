use super::*;

#[test]
fn limits_multiport_connections_before_emission() {
    for parent in ["deployment", "reactor Host"] {
        for width in [10_000u64, 10_001, i64::MAX as u64] {
            let source = format!(
                "reactor A {{ output [{width}] out:int }}
                 reactor B {{ input [{width}] inp:int }}
                 {parent} {{ instance x:A=A() instance y:B=B() x.out -> y.inp }}"
            );
            check(&source, |model| {
                let result = model.elaborate(&mut ElabContext::new(model));
                if width == 10_000 {
                    // The connection stays one AST node; emission splits it.
                    let expanded = result.unwrap();
                    let connections = match &expanded.deployment {
                        Some(d) => links(d).len(),
                        None => expanded.reactors[2]
                            .body
                            .iter()
                            .filter(|b| matches!(b, ReactorBodyItem::Connection(_)))
                            .count(),
                    };
                    assert_eq!(connections, 1);
                } else {
                    let errors = result.err().expect("must reject excessive width");
                    assert_eq!(errors.len(), 1);
                    assert_eq!(errors[0].message,
                        "multiport connection expansion exceeds the limit of 10000 channel connections");
                }
            });
        }
    }
}

#[test]
fn bank_multiports_pair_members_then_channels() {
    let source = BANKS
        .replace("output out", "output [2] out")
        .replace("input inp", "input [2] inp");
    check(&source, |model| {
        let expanded = deployment(model).unwrap();
        assert_eq!(
            links(&expanded),
            (0..3)
                .map(|i| (format!("x_{i}.out"), format!("y_{i}.inp")))
                .collect::<Vec<_>>()
        );
    });
    let lines = connects(&source);
    assert_eq!(lines.len(), 6);
    for (n, line) in lines.iter().enumerate() {
        assert_eq!(attribute(line, "source_port_index"), Some(n as u64 % 2));
        assert_eq!(attribute(line, "dest_port_index"), Some(n as u64 % 2));
        assert_eq!(attribute(line, "unique_id"), Some(0));
    }
}

#[test]
fn emits_one_operation_per_channel() {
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
            let lines = connects(&source);
            assert_eq!(lines.len(), 1 + 2 * width as usize);
            assert_eq!(attribute(&lines[0], "unique_id"), Some(0));
            assert_eq!(attribute(&lines[0], "source_port_index"), None);
            for (n, line) in lines[1..].iter().enumerate() {
                let group = 1 + (n as u64) / width;
                assert_eq!(attribute(line, "unique_id"), Some(group));
                assert_eq!(attribute(line, "source_port_index"), Some(n as u64 % width));
                assert_eq!(
                    (attribute(line, "source_port"), attribute(line, "dest_port")),
                    (Some(1), Some(1))
                );
                assert_eq!(attribute(line, "after"), Some(group * 10_000_000));
            }
        }
    }
}

#[test]
fn width_one_multiports_keep_channel_coordinates() {
    for (output, input) in [("[1]", ""), ("", "[1]"), ("[1]", "[1]")] {
        let source = format!(
            "reactor A {{ output {output} out:int }} reactor B {{ input {input} inp:int }}
             deployment {{ instance x:A=A() instance y:B=B() x.out -> y.inp }}"
        );
        let lines = connects(&source);
        assert_eq!(lines.len(), 1);
        assert_eq!(attribute(&lines[0], "source_port_index"), Some(0));
    }
}
