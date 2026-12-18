//! `ulf-parser --stages`: shows every pipeline stage of one program, for
//! explaining the frontend. The normal pipeline does not use this module.
use crate::ast::*;
use std::collections::HashMap;
use std::fmt::Write;

/// The AST as a tree of reactors, deployment and their body items. Nodes made
/// by elaboration are marked with the declaration they come from.
pub fn ast_tree(model: &Model<'_>) -> String {
    let mut out = String::from("Model\n");
    let mut roots: Vec<(String, Vec<String>)> = model
        .reactors
        .iter()
        .map(|r| {
            let name = r.name.as_ref().map_or("", |n| &*n.value);
            let items = r.body.iter().map(item_line).collect();
            (format!("reactor {name}"), items)
        })
        .collect();
    if let Some(d) = &model.deployment {
        let items = d
            .body
            .iter()
            .map(|item| match item {
                DeploymentBodyItem::Instantiation(i) => instance_line(i),
                DeploymentBodyItem::Connection(c) => connection_line(c),
            })
            .collect();
        roots.push(("deployment".into(), items));
    }
    for (r, (root, items)) in roots.iter().enumerate() {
        let last_root = r + 1 == roots.len();
        let _ = writeln!(
            out,
            "{}{root}",
            if last_root {
                "└── "
            } else {
                "├── "
            }
        );
        for (i, item) in items.iter().enumerate() {
            let _ = writeln!(
                out,
                "{}{}{item}",
                if last_root { "    " } else { "│   " },
                if i + 1 == items.len() {
                    "└── "
                } else {
                    "├── "
                }
            );
        }
    }
    out
}

fn line(span: pest::Span<'_>) -> usize {
    span.start_pos().line_col().0
}

fn instance_line(i: &Instantiation<'_>) -> String {
    if i.instance.is_generated() {
        format!(
            "{:<34}+ generated from bank `{}` (line {})",
            i.summary(),
            i.instance.span.as_str(),
            line(i.instance.span)
        )
    } else {
        i.summary()
    }
}

fn connection_line(c: &Connection<'_>) -> String {
    let copied = c.lhs.ports.iter().chain(&c.rhs).find_map(|v| match v {
        VarRef::Dotted(d) if d.container.is_generated() => Some(d.container.span),
        _ => None,
    });
    match copied {
        Some(span) => format!(
            "{:<34}~ copy of the connection on line {}",
            c.summary(),
            line(span)
        ),
        None => c.summary(),
    }
}

fn item_line(item: &ReactorBodyItem<'_>) -> String {
    match item {
        ReactorBodyItem::Instantiation(i) => instance_line(i),
        ReactorBodyItem::Connection(c) => connection_line(c),
        other => other.summary(),
    }
}

/// The instance, connection and forwarding operations of emitted MLIR, per
/// reactor, without types and locations. Instance names come from locations.
pub fn mlir_structure(mlir: &str) -> String {
    let names: HashMap<&str, &str> = mlir
        .lines()
        .filter_map(|l| {
            let (alias, rest) = l.split_once(" = loc(\"")?;
            Some((alias.trim(), rest.strip_suffix("\")")?))
        })
        .collect();
    let mut out = String::new();
    let mut pending = Vec::new();
    for l in mlir.lines() {
        let t = l.trim();
        if t.contains("\"rflow.instance\"")
            || t.contains("\"rflow.connect\"")
            || t.contains("\"rflow.port_forward\"")
        {
            let alias = t.rsplit_once("loc(").and_then(|(_, a)| a.strip_suffix(')'));
            let op = t.split(" : (").next().unwrap_or(t);
            let name = alias
                .and_then(|a| names.get(a))
                .map(|n| format!("    // {n}"));
            let is_instance = t.contains("\"rflow.instance\"");
            pending.push(format!(
                "  {op}{}",
                if is_instance {
                    name.unwrap_or_default()
                } else {
                    String::new()
                }
            ));
        } else if t.starts_with("}) {") {
            if let Some(sym) = t
                .split("sym_name = \"")
                .nth(1)
                .and_then(|s| s.split('"').next())
            {
                if !pending.is_empty() {
                    let _ = writeln!(out, "@{sym}:");
                    for p in pending.drain(..) {
                        let _ = writeln!(out, "{p}");
                    }
                }
            }
        }
    }
    out
}

/// A stage of `--stages`, in pipeline order.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, clap::ValueEnum)]
pub enum Stage {
    /// The LF source.
    Read,
    /// The AST as parsed.
    Parse,
    /// validate() on the parsed AST.
    Validate,
    /// The elaborate() calls of each round.
    Elaborate,
    /// The AST after elaboration.
    Expanded,
    /// validate() on the expanded AST.
    Revalidate,
    /// The instances and connections of the emitted MLIR.
    Emit,
}

impl Stage {
    pub fn name(self) -> &'static str {
        match self {
            Self::Read => "read",
            Self::Parse => "parse",
            Self::Validate => "validate",
            Self::Elaborate => "elaborate",
            Self::Expanded => "expanded",
            Self::Revalidate => "revalidate",
            Self::Emit => "emit",
        }
    }

    fn title(self) -> &'static str {
        match self {
            Self::Read => "LF source",
            Self::Parse => "initial AST",
            Self::Validate => "validate(initial AST)",
            Self::Elaborate => "elaborate(): recursive calls, then validate() in each round",
            Self::Expanded => "expanded AST (+ generated, ~ copied; locations kept)",
            Self::Revalidate => "validate(expanded AST): the same validate()",
            Self::Emit => "MLIR emission: instances and connections",
        }
    }
}

fn header(out: &mut String, stage: Stage) {
    let _ = writeln!(out, "\n== {}: {} ==", stage.name(), stage.title());
}

/// Section `stage` of the output of [`run`], from its header to the next.
fn section(out: &str, stage: Stage) -> String {
    let start = format!("\n== {}: ", stage.name());
    let Some(begin) = out.find(&start) else {
        return String::new();
    };
    let rest = &out[begin + 1..];
    let end = rest.find("\n\n== ").map_or(rest.len(), |i| i + 1);
    rest[..end].to_string()
}

/// The output of [`run`]: the stages that ran, and where an error stopped
/// the pipeline (stage and error count).
pub struct Stages {
    pub text: String,
    pub stopped: Option<(Stage, usize)>,
}

impl Stages {
    /// `stage` alone, or why it did not run.
    pub fn stage(&self, stage: Stage) -> String {
        match self.stopped {
            Some((at, errors)) if stage > at => format!(
                "== {}: not run: stopped at {} with {errors} error(s) ==\n",
                stage.name(),
                at.name()
            ),
            _ => section(&self.text, stage),
        }
    }
}

fn stop(mut out: String, stage: Stage, errors: usize, report: &str) -> Stages {
    out.push_str(report);
    let _ = writeln!(
        out,
        "stopped here with {errors} error(s); the later stages do not run"
    );
    Stages {
        text: out,
        stopped: Some((stage, errors)),
    }
}

fn rendered(
    diagnostics: Vec<crate::validation::ast_validation::ValidationError>,
    name: &str,
    src: &str,
) -> (usize, String) {
    let mut buffer = Vec::new();
    let errors = crate::report_diagnostics(diagnostics, name, src, &mut buffer);
    (errors, String::from_utf8_lossy(&buffer).into_owned())
}

/// Runs the pipeline on `src` stage by stage and describes each stage. An
/// error ends the run at its stage, which then shows the diagnostics.
pub fn run(src: &str, name: &str) -> miette::Result<Stages> {
    let mut out = String::new();
    header(&mut out, Stage::Read);
    out.push_str(src.trim_end());
    out.push('\n');

    header(&mut out, Stage::Parse);
    let ast = match crate::ULFParser::parse_syntax(src, name) {
        Ok(ast) => ast,
        Err(report) => return Ok(stop(out, Stage::Parse, 1, &format!("{report:?}\n"))),
    };
    out.push_str(&ast_tree(&ast));

    header(&mut out, Stage::Validate);
    let diagnostics = crate::validation::validate(&ast);
    let warnings = diagnostics.iter().filter(|d| !d.is_error()).count();
    let (errors, report) = rendered(diagnostics, name, src);
    if errors > 0 {
        return Ok(stop(out, Stage::Validate, errors, &report));
    }
    out.push_str(&report);
    let elaborated = crate::elaboration::is_elaborated(&ast);
    let _ = writeln!(
        out,
        "0 error(s), {warnings} warning(s); {}, so is_elaborated() = {}",
        if elaborated {
            "no banks to expand"
        } else {
            "banks present"
        },
        elaborated
    );

    header(&mut out, Stage::Elaborate);
    let elaboration = match crate::elaboration::elaborate_traced(&ast) {
        Ok(elaboration) => elaboration,
        Err(diagnostics) => {
            let (errors, report) = rendered(diagnostics, name, src);
            return Ok(stop(out, Stage::Elaborate, errors, &report));
        }
    };
    for line in &elaboration.trace {
        let _ = writeln!(out, "{line}");
    }

    header(&mut out, Stage::Expanded);
    out.push_str(&ast_tree(&elaboration.model));
    header(&mut out, Stage::Revalidate);
    let diagnostics = crate::validation::validate(&elaboration.model);
    let _ = writeln!(
        out,
        "{} error(s), {} warning(s) after {} round(s); is_elaborated() = {}",
        diagnostics.iter().filter(|d| d.is_error()).count(),
        diagnostics.iter().filter(|d| !d.is_error()).count(),
        elaboration.rounds,
        crate::elaboration::is_elaborated(&elaboration.model)
    );

    let mlir = crate::ULFParser::ast_to_mlir(&elaboration.model)?;
    header(&mut out, Stage::Emit);
    out.push_str(&mlir_structure(&mlir));
    Ok(Stages {
        text: out,
        stopped: None,
    })
}
