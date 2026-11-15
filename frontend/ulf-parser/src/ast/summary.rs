//! One-line summaries of AST nodes, for the stage dump and the elaboration trace.
use super::*;

fn type_text(t: Option<&TypeRef<'_>>) -> String {
    match t {
        None => String::new(),
        Some(TypeRef::Time(_)) => ": time".into(),
        Some(TypeRef::Code(c)) => format!(": {{={}=}}", c.body.as_str().trim()),
        Some(TypeRef::Generic(g)) => {
            let name: Vec<_> = g.name.parts.iter().map(|p| &*p.value).collect();
            format!(": {}", name.join("."))
        }
    }
}

fn width_text(w: Option<&WidthSpec<'_>>) -> String {
    match w.map(|w| w.terms.as_slice()) {
        None => String::new(),
        Some([WidthTerm::Integer(n)]) => format!("[{}] ", n.value),
        Some(_) => "[..] ".into(),
    }
}

fn list(refs: &[VarRef<'_>]) -> String {
    refs.iter()
        .map(VarRef::summary)
        .collect::<Vec<_>>()
        .join(", ")
}

impl VarRef<'_> {
    pub fn summary(&self) -> String {
        match self {
            VarRef::Dotted(d) => format!("{}.{}", d.container.value, d.variable.value),
            VarRef::Simple(s) => s.name.value.to_string(),
            VarRef::Interleaved(i) => match &i.container {
                Some(c) => format!("interleaved({}.{})", c.value, i.variable.value),
                None => format!("interleaved({})", i.variable.value),
            },
        }
    }
}

impl Instantiation<'_> {
    pub fn summary(&self) -> String {
        format!(
            "instance {}{}: {}",
            width_text(self.width.as_ref()),
            self.instance.value,
            self.reactor.value
        )
    }
}

impl Connection<'_> {
    pub fn summary(&self) -> String {
        let arrow = if self.physical_port.is_some() {
            "~>"
        } else {
            "->"
        };
        let after = self
            .after
            .as_ref()
            .map(|a| format!(" after {}", a.span.as_str().trim()))
            .unwrap_or_default();
        format!(
            "{} {arrow} {}{after}",
            list(&self.lhs.ports),
            list(&self.rhs)
        )
    }
}

impl ReactorBodyItem<'_> {
    pub fn summary(&self) -> String {
        match self {
            Self::Preamble(_) => "preamble".into(),
            Self::Init(_) => "init".into(),
            Self::Method(_) => "method".into(),
            Self::StateVar(s) => {
                format!("state {}{}", s.name.value, type_text(s.type_ref.as_ref()))
            }
            Self::InputPort(p) => format!(
                "input {}{}{}",
                width_text(p.width.as_ref()),
                p.name.value,
                type_text(p.type_ref.as_ref())
            ),
            Self::OutputPort(p) => format!(
                "output {}{}{}",
                width_text(p.width.as_ref()),
                p.name.value,
                type_text(p.type_ref.as_ref())
            ),
            Self::Timer(t) => format!("timer {}", t.name.value),
            Self::Action(a) => format!("action {}{}", a.name.value, type_text(a.type_ref.as_ref())),
            Self::Instantiation(i) => i.summary(),
            Self::Connection(c) => c.summary(),
            Self::Reaction(r) => {
                let triggers: Vec<_> = r
                    .sources
                    .iter()
                    .map(|t| match t {
                        TriggerRef::Builtin(b) => b.trigger.span.as_str().to_string(),
                        TriggerRef::Var(v) => v.summary(),
                    })
                    .collect();
                let effects = r
                    .effects
                    .as_ref()
                    .map(|e| format!(" -> {}", list(&e.value)))
                    .unwrap_or_default();
                format!("reaction({}){effects}", triggers.join(", "))
            }
        }
    }
}

impl DeploymentBodyItem<'_> {
    pub fn summary(&self) -> String {
        match self {
            Self::Instantiation(i) => i.summary(),
            Self::Connection(c) => c.summary(),
        }
    }
}
