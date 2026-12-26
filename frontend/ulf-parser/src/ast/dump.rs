//! AST dump in the spirit of clang's `-ast-dump` (text) and `-ast-dump=json`.
//!
//! Three parts that do not know about each other:
//! - a node (`AstNode`) only describes itself: kind, name, fields and children;
//! - a walker (`walk_recursive`, `walk_iterative`) decides the visiting order;
//! - a format (`Format`: `Json`, `Text`) turns each visit into output.
use super::*;

pub type Fields = Vec<(&'static str, String)>;

pub trait AstNode {
    fn kind(&self) -> &'static str;
    fn name(&self) -> Option<&Identifier<'_>>;
    /// Each node takes itself apart without `..`, here or in `children`: a new struct field does
    /// not compile until the dump prints it or skips it with `_`.
    fn fields(&self) -> Fields;
    fn children(&self) -> Vec<&dyn AstNode>;
}

/// Gets one `open` when the walk enters a node and one `close` when it leaves it.
pub trait Format {
    fn open(&mut self, node: &dyn AstNode);
    fn close(&mut self);
    fn finish(&mut self) -> String;
}

#[derive(Clone, Copy, Debug, clap::ValueEnum)]
pub enum DumpFormat {
    Text,
    Json,
}

#[derive(Clone, Copy, Debug, clap::ValueEnum)]
pub enum Walk {
    Recursive,
    Iterative,
}

pub fn dump(model: &Model<'_>, format: DumpFormat, walk: Walk) -> String {
    let mut format: Box<dyn Format> = match format {
        DumpFormat::Text => Box::new(Text::default()),
        DumpFormat::Json => Box::new(Json::default()),
    };
    match walk {
        Walk::Recursive => walk_recursive(model, format.as_mut()),
        Walk::Iterative => walk_iterative(model, format.as_mut()),
    }
    format.finish()
}

// ---------------------------------------------------------------------------
// Walkers
// ---------------------------------------------------------------------------

/// The call stack remembers where we are.
pub fn walk_recursive(node: &dyn AstNode, format: &mut dyn Format) {
    format.open(node);
    for child in node.children() {
        walk_recursive(child, format);
    }
    format.close();
}

/// One loop and our own stack, so a deep AST cannot overflow the call stack.
pub fn walk_iterative(root: &dyn AstNode, format: &mut dyn Format) {
    enum Step<'a> {
        Open(&'a dyn AstNode),
        Close,
    }
    let mut stack = vec![Step::Open(root)];
    while let Some(step) = stack.pop() {
        match step {
            Step::Close => format.close(),
            Step::Open(node) => {
                format.open(node);
                stack.push(Step::Close);
                // Reversed, so the first child is popped first.
                stack.extend(node.children().into_iter().rev().map(Step::Open));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Formats
// ---------------------------------------------------------------------------

fn loc(name: &Identifier<'_>) -> (usize, usize) {
    name.span.start_pos().line_col()
}

/// `{"kind":..,"name":..,"loc":{..},<fields>,"inner":[..]}`, laid out like
/// `clang -ast-dump=json`: one field per line, so FileCheck can match it.
#[derive(Default)]
pub struct Json {
    out: String,
    /// One entry per open node: has its `"inner": [` been written yet?
    open: Vec<bool>,
}

impl Json {
    /// Starts a new line, `extra` spaces deeper than the innermost open node.
    fn line(&mut self, extra: usize) {
        let indent = 2 * self.open.len().saturating_sub(1) + extra;
        self.out.push('\n');
        self.out.push_str(&" ".repeat(indent));
    }

    fn key(&mut self, key: &str) {
        self.line(1);
        self.out.push_str(&format!("\"{key}\": "));
    }

    fn string(&mut self, s: &str) {
        self.out.push('"');
        for c in s.chars() {
            match c {
                '"' => self.out.push_str("\\\""),
                '\\' => self.out.push_str("\\\\"),
                '\n' => self.out.push_str("\\n"),
                c if (c as u32) < 0x20 => self.out.push_str(&format!("\\u{:04x}", c as u32)),
                c => self.out.push(c),
            }
        }
        self.out.push('"');
    }
}

impl Format for Json {
    fn open(&mut self, node: &dyn AstNode) {
        if let Some(parent_has_inner) = self.open.last_mut() {
            let first = !std::mem::replace(parent_has_inner, true);
            self.out.push(',');
            if first {
                self.key("inner");
                self.out.push('[');
            }
            self.line(2);
        }
        self.open.push(false);
        self.out.push('{');
        self.key("kind");
        self.string(node.kind());
        if let Some(name) = node.name() {
            self.out.push(',');
            self.key("name");
            self.string(&name.value);
            let (line, col) = loc(name);
            self.out.push(',');
            self.key("loc");
            self.out.push('{');
            self.line(2);
            self.out.push_str(&format!("\"line\": {line},"));
            self.line(2);
            self.out.push_str(&format!("\"col\": {col}"));
            self.line(1);
            self.out.push('}');
        }
        for (key, value) in node.fields() {
            self.out.push(',');
            self.key(key);
            self.string(&value);
        }
    }

    fn close(&mut self) {
        if self.open.last() == Some(&true) {
            self.line(1);
            self.out.push(']');
        }
        self.line(0);
        self.out.push('}');
        self.open.pop();
    }

    fn finish(&mut self) -> String {
        self.out.push('\n');
        std::mem::take(&mut self.out)
    }
}

/// One line per node, indented by depth, like `clang -ast-dump`.
#[derive(Default)]
pub struct Text {
    out: String,
    depth: usize,
}

impl Format for Text {
    fn open(&mut self, node: &dyn AstNode) {
        self.out.push_str(&"  ".repeat(self.depth));
        self.out.push_str(node.kind());
        if let Some(name) = node.name() {
            let (line, col) = loc(name);
            self.out
                .push_str(&format!(" {} <{line}:{col}>", name.value));
        }
        for (key, value) in node.fields() {
            self.out.push_str(&format!(" {key}={value:?}"));
        }
        self.out.push('\n');
        self.depth += 1;
    }

    fn close(&mut self) {
        self.depth -= 1;
    }

    fn finish(&mut self) -> String {
        std::mem::take(&mut self.out)
    }
}

// ---------------------------------------------------------------------------
// Nodes
// ---------------------------------------------------------------------------

/// Keeps only the fields that are present.
fn fields<const N: usize>(pairs: [(&'static str, Option<String>); N]) -> Fields {
    pairs
        .into_iter()
        .filter_map(|(key, value)| value.map(|v| (key, v)))
        .collect()
}

fn ty(t: Option<&TypeRef<'_>>) -> Option<String> {
    t.map(|t| match t {
        TypeRef::Time(_) => "time".into(),
        TypeRef::Code(c) => format!("{{={}=}}", c.body.as_str().trim()),
        TypeRef::Generic(g) => {
            let parts: Vec<_> = g.name.parts.iter().map(|p| &*p.value).collect();
            parts.join(".")
        }
    })
}

fn width(w: Option<&WidthSpec<'_>>) -> Option<String> {
    w.map(|w| match w.terms.as_slice() {
        [WidthTerm::Integer(n)] => format!("[{}]", n.value),
        _ => "[..]".into(),
    })
}

fn reference(r: &VarRef<'_>) -> String {
    match r {
        VarRef::Dotted(d) => format!("{}.{}", d.container.value, d.variable.value),
        VarRef::Simple(s) => s.name.value.to_string(),
        VarRef::Interleaved(i) => match &i.container {
            Some(c) => format!("interleaved({}.{})", c.value, i.variable.value),
            None => format!("interleaved({})", i.variable.value),
        },
    }
}

fn list(refs: &[VarRef<'_>]) -> String {
    refs.iter().map(reference).collect::<Vec<_>>().join(", ")
}

fn expr(e: &Expression<'_>) -> String {
    match e {
        Expression::Time(TimeVal::Duration(d)) => {
            format!("{} {}", d.value.value, d.unit.name.value)
        }
        Expression::Time(TimeVal::Forever(_)) => "forever".into(),
        Expression::Time(TimeVal::Never(_)) => "never".into(),
        Expression::Code(c) => c.code.body.as_str().trim().into(),
        Expression::ParamRef(p) => p.name.value.to_string(),
        Expression::Literal(l) => match &l.literal {
            Literal::Str(s) => s.span.as_str().into(),
            Literal::Char(c) => c.span.as_str().into(),
            Literal::Float(f) => f.value.to_string(),
            Literal::Int(i) => i.value.to_string(),
            Literal::Bool(b) => b.value.to_string(),
        },
    }
}

fn args(arguments: &[MethodArgument<'_>]) -> Option<String> {
    let args: Vec<_> = arguments
        .iter()
        .map(|a| match ty(a.type_ref.as_ref()) {
            Some(t) => format!("{}: {t}", a.name.value),
            None => a.name.value.to_string(),
        })
        .collect();
    (!args.is_empty()).then(|| args.join(", "))
}

fn nodes<T: AstNode>(items: &[T]) -> Vec<&dyn AstNode> {
    items.iter().map(|n| n as &dyn AstNode).collect()
}

fn flag<T>(present: &Option<T>) -> Option<String> {
    present.as_ref().map(|_| "true".to_string())
}

impl AstNode for Model<'_> {
    fn kind(&self) -> &'static str {
        "Model"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        None
    }
    fn fields(&self) -> Fields {
        vec![]
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        let Model {
            modules: _,
            use_decls: _,
            preambles,
            reactors,
            deployment,
            _eoi,
        } = self;
        let mut children = nodes(preambles);
        children.extend(nodes(reactors));
        if let Some(d) = deployment {
            children.push(d);
        }
        children
    }
}

impl AstNode for Reactor<'_> {
    fn kind(&self) -> &'static str {
        "Reactor"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        self.name.as_ref()
    }
    fn fields(&self) -> Fields {
        vec![]
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        let Reactor {
            annotations: _,
            name: _,
            type_parms: _,
            params,
            body,
        } = self;
        let mut children = params.as_ref().map_or(vec![], |p| nodes(&p.params));
        children.extend(nodes(body));
        children
    }
}

impl AstNode for Parameter<'_> {
    fn kind(&self) -> &'static str {
        "Parameter"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let Parameter {
            annotations: _,
            name: _,
            type_ref,
            initializer,
        } = self;
        fields([
            ("type", ty(type_ref.as_ref())),
            ("init", initializer.as_ref().map(|i| expr(&i.expr))),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Deployment<'_> {
    fn kind(&self) -> &'static str {
        "Deployment"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        self.name.as_ref()
    }
    fn fields(&self) -> Fields {
        vec![]
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        let Deployment {
            annotations: _,
            name: _,
            body,
        } = self;
        nodes(body)
    }
}

/// An enum node forwards to the node it holds.
macro_rules! forward {
    ($enum:ident { $($variant:ident),* }) => {
        impl $enum<'_> {
            // No `_ =>` arm: a new variant does not compile until it implements AstNode.
            fn node(&self) -> &dyn AstNode {
                match self {
                    $(Self::$variant(n) => n,)*
                }
            }
        }
        impl AstNode for $enum<'_> {
            fn kind(&self) -> &'static str {
                self.node().kind()
            }
            fn name(&self) -> Option<&Identifier<'_>> {
                self.node().name()
            }
            fn fields(&self) -> Fields {
                self.node().fields()
            }
            fn children(&self) -> Vec<&dyn AstNode> {
                self.node().children()
            }
        }
    };
}
forward!(ReactorBodyItem {
    Preamble,
    Init,
    StateVar,
    Method,
    InputPort,
    OutputPort,
    Timer,
    Action,
    Instantiation,
    Connection,
    Reaction
});
forward!(DeploymentBodyItem {
    Instantiation,
    Connection
});

impl AstNode for Preamble<'_> {
    fn kind(&self) -> &'static str {
        "Preamble"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        None
    }
    fn fields(&self) -> Fields {
        let Preamble { code: _ } = self;
        vec![]
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Init<'_> {
    fn kind(&self) -> &'static str {
        "Init"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        None
    }
    fn fields(&self) -> Fields {
        let Init { arguments, body: _ } = self;
        fields([("args", args(arguments))])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Method<'_> {
    fn kind(&self) -> &'static str {
        "Method"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        self.name.as_ref()
    }
    fn fields(&self) -> Fields {
        let Method {
            is_const,
            name: _,
            arguments,
            return_type,
            body: _,
        } = self;
        fields([
            ("args", args(arguments)),
            ("returns", ty(return_type.as_ref())),
            ("const", flag(is_const)),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for StateVar<'_> {
    fn kind(&self) -> &'static str {
        "StateVar"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let StateVar {
            annotations: _,
            reset,
            name: _,
            type_ref,
            initializer,
        } = self;
        fields([
            ("type", ty(type_ref.as_ref())),
            ("init", initializer.as_ref().map(|i| expr(&i.expr))),
            ("reset", flag(reset)),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for InputPort<'_> {
    fn kind(&self) -> &'static str {
        "InputPort"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let InputPort {
            annotations: _,
            is_mutable,
            width: size,
            name: _,
            type_ref,
        } = self;
        fields([
            ("type", ty(type_ref.as_ref())),
            ("width", width(size.as_ref())),
            ("mutable", flag(is_mutable)),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for OutputPort<'_> {
    fn kind(&self) -> &'static str {
        "OutputPort"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let OutputPort {
            annotations: _,
            width: size,
            name: _,
            type_ref,
        } = self;
        fields([
            ("type", ty(type_ref.as_ref())),
            ("width", width(size.as_ref())),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Timer<'_> {
    fn kind(&self) -> &'static str {
        "Timer"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let Timer {
            annotations: _,
            name: _,
            offset,
            period,
        } = self;
        fields([
            ("offset", offset.as_ref().map(expr)),
            ("period", period.as_ref().map(expr)),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Action<'_> {
    fn kind(&self) -> &'static str {
        "Action"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.name)
    }
    fn fields(&self) -> Fields {
        let Action {
            annotations: _,
            origin,
            name: _,
            min_delay,
            min_spacing,
            policy,
            type_ref,
        } = self;
        fields([
            ("origin", origin.as_ref().map(|o| o.identifier.to_string())),
            ("type", ty(type_ref.as_ref())),
            ("min_delay", min_delay.as_ref().map(expr)),
            ("min_spacing", min_spacing.as_ref().map(expr)),
            (
                "policy",
                policy.as_ref().map(|p| p.span.as_str().to_string()),
            ),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Instantiation<'_> {
    fn kind(&self) -> &'static str {
        "Instantiation"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.instance)
    }
    fn fields(&self) -> Fields {
        let Instantiation {
            annotations: _,
            width: size,
            instance: _,
            reactor,
            constructor: _,
            type_args: _,
            assignments: _,
        } = self;
        fields([
            ("reactor", Some(reactor.value.to_string())),
            ("width", width(size.as_ref())),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        nodes(&self.assignments)
    }
}

impl AstNode for Assignment<'_> {
    fn kind(&self) -> &'static str {
        "Assignment"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        Some(&self.param)
    }
    fn fields(&self) -> Fields {
        let Assignment {
            param: _,
            initializer,
        } = self;
        fields([("value", Some(expr(&initializer.expr)))])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Connection<'_> {
    fn kind(&self) -> &'static str {
        "Connection"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        None
    }
    fn fields(&self) -> Fields {
        let Connection {
            annotations: _,
            lhs: ConnectionLhs { ports, iterated },
            physical_port,
            rhs,
            after,
        } = self;
        fields([
            ("from", Some(list(ports))),
            ("to", Some(list(rhs))),
            ("after", after.as_ref().map(|a| expr(&a.expression))),
            ("physical", flag(physical_port)),
            ("iterated", flag(iterated)),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

impl AstNode for Reaction<'_> {
    fn kind(&self) -> &'static str {
        "Reaction"
    }
    fn name(&self) -> Option<&Identifier<'_>> {
        self.name.as_ref()
    }
    fn fields(&self) -> Fields {
        let Reaction {
            annotations: _,
            name: _,
            sources,
            observers,
            effects,
            body: _,
            tardy: _,
            deadline,
        } = self;
        let triggers: Vec<_> = sources
            .iter()
            .map(|t| match t {
                TriggerRef::Builtin(b) => b.trigger.span.as_str().to_string(),
                TriggerRef::Var(v) => reference(v),
            })
            .collect();
        fields([
            ("triggers", Some(triggers.join(", "))),
            ("uses", observers.as_ref().map(|o| list(&o.value))),
            ("effects", effects.as_ref().map(|e| list(&e.value))),
            ("deadline", deadline.as_ref().map(|d| expr(&d.delay))),
        ])
    }
    fn children(&self) -> Vec<&dyn AstNode> {
        vec![]
    }
}

#[cfg(test)]
mod tests {
    use super::{dump, DumpFormat, Walk};

    const SRC: &str = "reactor A(n: int = 2) {\n  timer t(0, 10 msec)\n}\ndeployment {\n  instance a: A = A(n = 3)\n}\n";

    fn run(format: DumpFormat) -> String {
        let ast = crate::ULFParser::parse_source(SRC, "A.ulf").unwrap();
        let recursive = dump(&ast, format, Walk::Recursive);
        assert_eq!(recursive, dump(&ast, format, Walk::Iterative));
        recursive
    }

    #[test]
    fn elaborated_banks() {
        let src = "reactor A { }\ndeployment { instance [2] x: A = A() }\n";
        let ast = crate::ULFParser::parse_source(src, "A.ulf").unwrap();
        let expanded = crate::elaboration::elaborate(&ast).unwrap();
        assert_eq!(
            dump(&expanded, DumpFormat::Text, Walk::Recursive),
            "Model
  Reactor A <1:9>
  Deployment
    Instantiation x_0 <2:27> reactor=\"A\"
    Instantiation x_1 <2:27> reactor=\"A\"
"
        );
    }

    #[test]
    fn json() {
        assert_eq!(
            run(DumpFormat::Json),
            r#"{
 "kind": "Model",
 "inner": [
  {
   "kind": "Reactor",
   "name": "A",
   "loc": {
    "line": 1,
    "col": 9
   },
   "inner": [
    {
     "kind": "Parameter",
     "name": "n",
     "loc": {
      "line": 1,
      "col": 11
     },
     "type": "int",
     "init": "2"
    },
    {
     "kind": "Timer",
     "name": "t",
     "loc": {
      "line": 2,
      "col": 9
     },
     "offset": "0",
     "period": "10 msec"
    }
   ]
  },
  {
   "kind": "Deployment",
   "inner": [
    {
     "kind": "Instantiation",
     "name": "a",
     "loc": {
      "line": 5,
      "col": 12
     },
     "reactor": "A",
     "inner": [
      {
       "kind": "Assignment",
       "name": "n",
       "loc": {
        "line": 5,
        "col": 21
       },
       "value": "3"
      }
     ]
    }
   ]
  }
 ]
}
"#
        );
    }

    #[test]
    fn text() {
        assert_eq!(
            run(DumpFormat::Text),
            "Model
  Reactor A <1:9>
    Parameter n <1:11> type=\"int\" init=\"2\"
    Timer t <2:9> offset=\"0\" period=\"10 msec\"
  Deployment
    Instantiation a <5:12> reactor=\"A\"
      Assignment n <5:21> value=\"3\"
"
        );
    }
}
