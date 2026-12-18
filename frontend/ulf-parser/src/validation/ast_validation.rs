use crate::ast::*;
#[derive(Debug, Clone, thiserror::Error)]
#[error("{message}")]
pub struct ValidationError {
    pub message: String,
    pub span: Option<(usize, usize)>,
    pub label: Option<miette::SourceSpan>,
    pub help: Option<String>,
    /// Only errors stop compilation; warnings are reported and emission continues.
    pub severity: miette::Severity,
}

// Written by hand because the derive only supports a fixed severity.
// Labels and help match the previous derived implementation.
impl miette::Diagnostic for ValidationError {
    fn severity(&self) -> Option<miette::Severity> {
        Some(self.severity)
    }

    fn help<'a>(&'a self) -> Option<Box<dyn std::fmt::Display + 'a>> {
        self.help
            .as_ref()
            .map(|help| Box::new(help) as Box<dyn std::fmt::Display + 'a>)
    }

    fn labels(&self) -> Option<Box<dyn Iterator<Item = miette::LabeledSpan> + '_>> {
        self.label.map(|span| {
            Box::new(std::iter::once(miette::LabeledSpan::new_with_span(
                Some(self.message.clone()),
                span,
            ))) as Box<dyn Iterator<Item = miette::LabeledSpan>>
        })
    }
}

impl ValidationError {
    fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
            span: None,
            label: None,
            help: None,
            severity: miette::Severity::Error,
        }
    }

    fn with_span(message: impl Into<String>, start: usize, end: usize) -> Self {
        Self {
            message: message.into(),
            span: Some((start, end)),
            label: Some((start, end - start).into()),
            help: None,
            severity: miette::Severity::Error,
        }
    }
}

impl ValidationError {
    pub fn at(message: impl Into<String>, span: pest::Span<'_>) -> Self {
        Self::with_span(message, span.start(), span.end())
    }
    pub fn help(mut self, help: impl Into<String>) -> Self {
        self.help = Some(help.into());
        self
    }
    pub fn warning(mut self) -> Self {
        self.severity = miette::Severity::Warning;
        self
    }
    pub fn is_error(&self) -> bool {
        self.severity == miette::Severity::Error
    }
}

pub trait Visitor<'i> {
    // ---- top-level ---------------------------------------------------------
    fn visit_model(&mut self, node: &Model<'i>);

    // ---- use declarations --------------------------------------------------
    fn visit_use_decl(&mut self, node: &UseDecl<'i>);
    fn visit_imported_module(&mut self, node: &ImportedModule<'i>);
    fn visit_module_path(&mut self, node: &ModulePath<'i>);
    fn visit_module_decl(&mut self, node: &ModuleDecl<'i>);

    // ---- preamble ----------------------------------------------------------
    fn visit_preamble(&mut self, node: &Preamble<'i>);

    // ---- reactor -----------------------------------------------------------
    fn visit_reactor(&mut self, node: &Reactor<'i>);
    fn visit_type_parms(&mut self, node: &TypeParms<'i>);
    fn visit_type_parm(&mut self, node: &TypeParm<'i>);
    fn visit_type_expr(&mut self, node: &TypeExpr<'i>);
    fn visit_reactor_params(&mut self, node: &ReactorParams<'i>);
    fn visit_reactor_body_item(&mut self, node: &ReactorBodyItem<'i>);

    // ---- state var ---------------------------------------------------------
    fn visit_state_var(&mut self, node: &StateVar<'i>);
    fn visit_initializer(&mut self, node: &Initializer<'i>);

    // ---- method ------------------------------------------------------------
    fn visit_method(&mut self, node: &Method<'i>);
    fn visit_method_argument(&mut self, node: &MethodArgument<'i>);

    // ---- init --------------------------------------------------------------
    fn visit_init(&mut self, node: &Init<'i>);

    // ---- ports -------------------------------------------------------------
    fn visit_input_port(&mut self, node: &InputPort<'i>);
    fn visit_output_port(&mut self, node: &OutputPort<'i>);

    // ---- timer -------------------------------------------------------------
    fn visit_timer(&mut self, node: &Timer<'i>);

    // ---- action ------------------------------------------------------------
    fn visit_action(&mut self, node: &Action<'i>);

    // ---- reaction ----------------------------------------------------------
    fn visit_reaction(&mut self, node: &Reaction<'i>);
    fn visit_source_ref(&mut self, node: &TriggerRef<'i>);
    fn visit_deadline(&mut self, node: &Deadline<'i>);
    fn visit_tardy(&mut self, node: &Tardy<'i>);

    // ---- instantiation -----------------------------------------------------
    fn visit_instantiation(&mut self, node: &Instantiation<'i>);
    fn visit_assignment(&mut self, node: &Assignment<'i>);

    // ---- connection --------------------------------------------------------
    fn visit_connection(&mut self, node: &Connection<'i>);
    fn visit_connection_lhs(&mut self, node: &ConnectionLhs<'i>);

    // ---- parameter ---------------------------------------------------------
    fn visit_parameter(&mut self, node: &Parameter<'i>);

    // ---- expressions -------------------------------------------------------
    fn visit_expression(&mut self, node: &Expression<'i>);

    // ---- time --------------------------------------------------------------
    fn visit_time_val(&mut self, node: &TimeVal<'i>);
    fn visit_time_duration(&mut self, node: &TimeDuration<'i>);
    fn visit_time_unit(&mut self, node: &TimeUnit<'i>);

    // ---- annotations --------------------------------------------------------
    fn visit_annotation(&mut self, node: &Annotation<'i>);
    fn visit_attr_parm(&mut self, node: &AttrParm<'i>);
    fn visit_attr_parm_value(&mut self, node: &AttrParmValue<'i>);
}

pub struct AstValidator {
    errors: Vec<ValidationError>,
    reactor_names: Vec<String>,
    current_reactor: Option<String>,
}

impl AstValidator {
    pub fn new() -> Self {
        Self {
            errors: Vec::new(),
            reactor_names: Vec::new(),
            current_reactor: None,
        }
    }

    pub fn into_errors(self) -> Vec<ValidationError> {
        self.errors
    }

    pub fn has_errors(&self) -> bool {
        self.errors.iter().any(ValidationError::is_error)
    }

    fn err(&mut self, msg: impl Into<String>) {
        self.errors.push(ValidationError::new(msg));
    }

    fn err_span(&mut self, msg: impl Into<String>, start: usize, end: usize) {
        self.errors
            .push(ValidationError::with_span(msg, start, end));
    }
}

impl<'i> AstValidator {
    fn walk_model(&mut self, node: &Model<'i>) {
        for m in &node.modules {
            self.visit_module_decl(m);
        }
        for use_decl in &node.use_decls {
            self.visit_use_decl(use_decl);
        }
        for pre in &node.preambles {
            self.visit_preamble(pre);
        }
        for r in &node.reactors {
            self.visit_reactor(r);
        }
    }

    fn walk_use_decl(&mut self, node: &UseDecl<'i>) {
        self.visit_module_path(&node.path);
        for m in &node.modules {
            self.visit_imported_module(m);
        }
    }

    fn walk_reactor(&mut self, node: &Reactor<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        if let Some(t) = &node.type_parms {
            self.visit_type_parms(t);
        }
        if let Some(p) = &node.params {
            self.visit_reactor_params(p);
        }
        for item in &node.body {
            self.visit_reactor_body_item(item);
        }
    }

    fn walk_reactor_body_item(&mut self, node: &ReactorBodyItem<'i>) {
        match node {
            ReactorBodyItem::Preamble(n) => self.visit_preamble(n),
            ReactorBodyItem::Init(n) => self.visit_init(n),
            ReactorBodyItem::StateVar(n) => self.visit_state_var(n),
            ReactorBodyItem::Method(n) => self.visit_method(n),
            ReactorBodyItem::InputPort(n) => self.visit_input_port(n),
            ReactorBodyItem::OutputPort(n) => self.visit_output_port(n),
            ReactorBodyItem::Timer(n) => self.visit_timer(n),
            ReactorBodyItem::Action(n) => self.visit_action(n),
            ReactorBodyItem::Instantiation(n) => self.visit_instantiation(n),
            ReactorBodyItem::Connection(n) => self.visit_connection(n),
            ReactorBodyItem::Reaction(n) => self.visit_reaction(n),
        }
    }

    fn walk_state_var(&mut self, node: &StateVar<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        if let Some(i) = &node.initializer {
            self.visit_initializer(i);
        }
    }

    fn walk_initializer(&mut self, node: &Initializer<'i>) {
        self.visit_expression(&node.expr);
    }

    fn walk_method(&mut self, node: &Method<'i>) {
        for arg in &node.arguments {
            self.visit_method_argument(arg);
        }
    }

    fn walk_init(&mut self, node: &Init<'i>) {
        for arg in &node.arguments {
            self.visit_method_argument(arg);
        }
    }

    fn walk_input_port(&mut self, node: &InputPort<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
    }

    fn walk_output_port(&mut self, node: &OutputPort<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
    }

    fn walk_timer(&mut self, node: &Timer<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        if let Some(o) = &node.offset {
            self.visit_expression(o);
        }
        if let Some(p) = &node.period {
            self.visit_expression(p);
        }
    }

    fn walk_action(&mut self, node: &Action<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        if let Some(d) = &node.min_delay {
            self.visit_expression(d);
        }
        if let Some(s) = &node.min_spacing {
            self.visit_expression(s);
        }
    }

    fn walk_reaction(&mut self, node: &Reaction<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        for t in &node.sources {
            self.visit_source_ref(t);
        }
        if let Some(t) = &node.tardy {
            self.visit_tardy(t);
        }
        if let Some(d) = &node.deadline {
            self.visit_deadline(d);
        }
    }

    fn walk_instantiation(&mut self, node: &Instantiation<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        for a in &node.assignments {
            self.visit_assignment(a);
        }
    }

    fn walk_connection(&mut self, node: &Connection<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        self.visit_connection_lhs(&node.lhs);
        if let Some(a) = &node.after {
            self.visit_expression(&a.expression);
        }
    }

    fn walk_connection_lhs(&mut self, node: &ConnectionLhs<'i>) {}

    fn walk_expression(&mut self, node: &Expression<'i>) {
        match node {
            Expression::Time(t) => self.visit_time_val(t),
            _ => {}
        }
    }

    fn walk_annotation(&mut self, node: &Annotation<'i>) {
        for p in &node.params {
            self.visit_attr_parm(p);
        }
    }

    fn walk_attr_parm(&mut self, node: &AttrParm<'i>) {
        self.visit_attr_parm_value(&node.value);
    }

    fn walk_attr_parm_value(&mut self, node: &AttrParmValue<'i>) {
        match node {
            AttrParmValue::Time(t) => self.visit_time_val(t),
            _ => {}
        }
    }

    fn walk_time_val(&mut self, node: &TimeVal<'i>) {
        match node {
            TimeVal::Forever(_) | TimeVal::Never(_) => {}
            TimeVal::Duration(d) => self.visit_time_duration(d),
        }
    }
}

// ============================================================================
// Visitor implementation
// ============================================================================

impl<'i> Visitor<'i> for AstValidator {
    fn visit_model(&mut self, node: &Model<'i>) {
        self.reactor_names = node
            .reactors
            .iter()
            .filter_map(|r| r.name.as_ref().map(|n| n.value.to_string()))
            .collect();

        self.walk_model(node);
    }

    fn visit_use_decl(&mut self, node: &UseDecl<'i>) {
        self.walk_use_decl(node);
    }

    fn visit_imported_module(&mut self, node: &ImportedModule<'i>) {}

    fn visit_module_path(&mut self, _node: &ModulePath<'i>) {}

    fn visit_module_decl(&mut self, node: &ModuleDecl<'i>) {}

    fn visit_preamble(&mut self, node: &Preamble<'i>) {}

    fn visit_reactor(&mut self, node: &Reactor<'i>) {
        let prev = self.current_reactor.clone();
        self.current_reactor = node.name.as_ref().map(|n| n.value.to_string());

        self.walk_reactor(node);
        self.current_reactor = prev;
    }

    fn visit_type_parms(&mut self, node: &TypeParms<'i>) {
        for p in &node.parms {
            self.visit_type_parm(p);
        }
    }

    fn visit_type_parm(&mut self, node: &TypeParm<'i>) {
        match node {
            TypeParm::Expr(e) => self.visit_type_expr(e),
            _ => {}
        }
    }

    fn visit_type_expr(&mut self, node: &TypeExpr<'i>) {}

    fn visit_reactor_params(&mut self, node: &ReactorParams<'i>) {
        for p in &node.params {
            self.visit_parameter(p);
        }
    }

    fn visit_reactor_body_item(&mut self, node: &ReactorBodyItem<'i>) {
        self.walk_reactor_body_item(node);
    }

    fn visit_state_var(&mut self, node: &StateVar<'i>) {
        self.walk_state_var(node);
    }

    fn visit_initializer(&mut self, node: &Initializer<'i>) {
        self.walk_initializer(node);
    }

    fn visit_method(&mut self, node: &Method<'i>) {
        self.walk_method(node);
    }

    fn visit_method_argument(&mut self, node: &MethodArgument<'i>) {}

    fn visit_init(&mut self, node: &Init<'i>) {
        self.walk_init(node);
    }

    fn visit_input_port(&mut self, node: &InputPort<'i>) {
        self.walk_input_port(node);
    }

    fn visit_output_port(&mut self, node: &OutputPort<'i>) {
        self.walk_output_port(node);
    }

    // ---- timer -------------------------------------------------------------

    fn visit_timer(&mut self, node: &Timer<'i>) {
        self.walk_timer(node);
    }

    fn visit_action(&mut self, node: &Action<'i>) {
        self.walk_action(node);
    }

    fn visit_reaction(&mut self, node: &Reaction<'i>) {
        self.walk_reaction(node);
    }

    fn visit_source_ref(&mut self, node: &TriggerRef<'i>) {}

    fn visit_deadline(&mut self, node: &Deadline<'i>) {
        self.visit_expression(&node.delay);
    }

    fn visit_tardy(&mut self, node: &Tardy<'i>) {}

    fn visit_instantiation(&mut self, node: &Instantiation<'i>) {
        self.walk_instantiation(node);
    }

    fn visit_assignment(&mut self, node: &Assignment<'i>) {
        self.visit_initializer(&node.initializer);
    }

    fn visit_connection(&mut self, node: &Connection<'i>) {
        self.walk_connection(node);
    }

    fn visit_connection_lhs(&mut self, node: &ConnectionLhs<'i>) {
        self.walk_connection_lhs(node);
    }

    fn visit_parameter(&mut self, node: &Parameter<'i>) {
        for attr in &node.annotations {
            self.visit_annotation(attr);
        }
        if let Some(i) = &node.initializer {
            self.visit_initializer(i);
        }
    }

    fn visit_expression(&mut self, node: &Expression<'i>) {
        self.walk_expression(node);
    }

    fn visit_time_val(&mut self, node: &TimeVal<'i>) {
        self.walk_time_val(node);
    }

    fn visit_time_duration(&mut self, node: &TimeDuration<'i>) {
        self.visit_time_unit(&node.unit);
    }

    fn visit_time_unit(&mut self, node: &TimeUnit<'i>) {
        let known_units = [
            "nsec", "ns", "usec", "us", "msec", "ms", "sec", "s", "min", "hour", "h", "day", "d",
            "week", "w",
        ];
        if !known_units.contains(&&*node.name.value) {
            self.errors.push(ValidationError::at(
                format!(
                    "Unknown time unit '{}'. Expected one of: {}",
                    node.name.value,
                    known_units.join(", ")
                ),
                node.name.span,
            ));
        }
    }

    fn visit_annotation(&mut self, node: &Annotation<'i>) {
        self.walk_annotation(node);
    }

    fn visit_attr_parm(&mut self, node: &AttrParm<'i>) {
        self.walk_attr_parm(node);
    }

    fn visit_attr_parm_value(&mut self, node: &AttrParmValue<'i>) {
        self.walk_attr_parm_value(node);
    }
}

pub fn validate<'i>(model: &Model<'i>) -> Vec<ValidationError> {
    let mut v = AstValidator::new();
    v.visit_model(model);
    v.into_errors()
}
