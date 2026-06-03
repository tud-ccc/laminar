use crate::Rule;
use from_pest::FromPest;
use pest::Span;

fn span_into_str(span: Span) -> &str {
    span.as_str()
}

// ============================================================================
// Top-level model
// ============================================================================

/// model = { SOI ~ target_decl ~ import_decl* ~ preamble* ~ reactor+ ~ EOI }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::model))]
pub struct Model<'i> {
    pub target: TargetDecl<'i>,
    pub imports: Vec<ImportDecl<'i>>,
    pub preambles: Vec<Preamble<'i>>,
    pub reactors: Vec<Reactor<'i>>,
    _eoi: Eoi,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::EOI))]
struct Eoi;
// ============================================================================
// Target declaration
// ============================================================================

/// target_decl = { "target" ~ identifier ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::target_decl))]
pub struct TargetDecl<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Import declarations
// ============================================================================

/// import_decl = { "import" ~ imported_reactor ~ ("," ~ imported_reactor)* ~ "from" ~ … ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::import_decl))]
pub struct ImportDecl<'i> {
    pub reactors: Vec<ImportedReactor<'i>>,
    pub path: ImportPath<'i>,
}

/// imported_reactor = { identifier ~ ("as" ~ identifier)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::imported_reactor))]
pub struct ImportedReactor<'i> {
    pub name: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// The path in an import can be a string literal or <angle-bracket path>.
/// Both alternatives share the same rule slot; we keep the raw span.
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::string_lit))]
pub struct StringLit<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::path))]
pub struct Path<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

/// Either a string literal or an angle-bracketed path.
/// imported_decl_path = { (string_lit | "<" ~ path ~ ">") }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::import_decl_path))]
pub enum ImportPath<'i> {
    StrPath(StringLit<'i>),
    Path(Path<'i>),
}

// ============================================================================
// Preamble
// ============================================================================

/// preamble = { visibility? ~ "preamble" ~ code }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::preamble))]
pub struct Preamble<'i> {
    pub visibility: Option<Visibility<'i>>,
    pub code: Code<'i>,
}

// ============================================================================
// Reactor declaration
// ============================================================================

/// reactor = { attribute* ~ reactor_modifier* ~ "reactor" ~ identifier? ~ type_parms?
///           ~ reactor_params? ~ ("at" ~ host)? ~ ("extends" ~ identifier ~ ("," ~ identifier)*)?
///           ~ "{" ~ reactor_body_item* ~ "}" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::reactor))]
pub struct Reactor<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub modifiers: Option<ReactorModifier<'i>>,
    pub name: Option<Identifier<'i>>,
    pub type_parms: Option<TypeParms<'i>>,
    pub params: Option<ReactorParams<'i>>,
    pub at_host: Option<Host<'i>>,
    pub extends: Vec<Identifier<'i>>, // 0..n super-reactors
    pub body: Vec<ReactorBodyItem<'i>>,
}

/// reactor_modifier = { "deployment" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::reactor_modifier))]
pub struct ReactorModifier<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub span: &'i str,
}

/// type_parms = { "<" ~ type_parm ~ ("," ~ type_parm)* ~ ">" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::type_parms))]
pub struct TypeParms<'i> {
    pub parms: Vec<TypeParm<'i>>,
}

/// type_parm = { code | type_expr }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::type_parm))]
pub enum TypeParm<'i> {
    Code(Code<'i>),
    Expr(TypeExpr<'i>),
}

/// type_expr = { identifier+ }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::type_expr))]
pub struct TypeExpr<'i> {
    pub parts: Vec<Identifier<'i>>,
}

/// reactor_params = { "(" ~ (parameter ~ ("," ~ parameter)*)? ~ ")" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::reactor_params))]
pub struct ReactorParams<'i> {
    pub params: Vec<Parameter<'i>>,
}

// ============================================================================
// Reactor body items  (the discriminated union)
// ============================================================================

/// reactor_body_item = { preamble | state_var | method | input_port | output_port
///                     | timer | action | watchdog | instantiation | connection
///                     | reaction | mode }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::reactor_body_item))]
pub enum ReactorBodyItem<'i> {
    Preamble(Preamble<'i>),
    StateVar(StateVar<'i>),
    Method(Method<'i>),
    InputPort(InputPort<'i>),
    OutputPort(OutputPort<'i>),
    Timer(Timer<'i>),
    Action(Action<'i>),
    Watchdog(Watchdog<'i>),
    Instantiation(Instantiation<'i>),
    Connection(Connection<'i>),
    Reaction(Reaction<'i>),
    Mode(Mode<'i>),
}

// ============================================================================
// State variable
// ============================================================================

/// state_var = { attribute* ~ "reset"? ~ "state" ~ identifier ~ (":" ~ type_ref)? ~ initializer? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::state_var))]
pub struct StateVar<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub reset: Option<Reset<'i>>, // presence of "reset" keyword
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
    pub initializer: Option<Initializer<'i>>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::state_var_reset))]
pub struct Reset<'i> {
    pub value: Identifier<'i>,
}

// ============================================================================
// Initializer
// ============================================================================

/// initializer = { ("=" ~ expression) | braced_list_expression | parenthesis_list_expression }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::initializer))]
pub enum Initializer<'i> {
    Assign(Expression<'i>),
    BracedList(BracedListExpression<'i>),
    ParenList(ParenthesisListExpression<'i>),
}

// ============================================================================
// Method
// ============================================================================

/// method = { "const"? ~ "method" ~ identifier ~ "(" ~ (method_argument ~ ("," ~ method_argument)*)? ~ ")"
///           ~ (":" ~ type_ref)? ~ code ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::method))]
pub struct Method<'i> {
    pub is_const: MethodConst<'i>,
    pub name: Identifier<'i>,
    pub arguments: Vec<MethodArgument<'i>>,
    pub return_type: Option<TypeRef<'i>>,
    pub body: Code<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::method_const))]
pub struct MethodConst<'i> {
    pub value: Option<Identifier<'i>>,
}
/// method_argument = { identifier ~ (":" ~ type_ref)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::method_argument))]
pub struct MethodArgument<'i> {
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

// ============================================================================
// Ports
// ============================================================================

/// input_port = { attribute* ~ input_port_mutable? ~ "input" ~ width_spec? ~ identifier ~ (":" ~ type_ref)?  ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::input_port))]
pub struct InputPort<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub is_mutable: Option<InputPortMutable<'i>>,
    pub width: Option<WidthSpec<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::input_port_mutable))]
pub struct InputPortMutable<'i> {
    pub value: Identifier<'i>,
}
/// output_port = { attribute* ~ "output" ~ width_spec? ~ identifier ~ (":" ~ type_ref)? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::output_port))]
pub struct OutputPort<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub width: Option<WidthSpec<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

// ============================================================================
// Timer
// ============================================================================

/// timer = { attribute* ~ "timer" ~ identifier ~ ("(" ~ expression ~ ("," ~ expression)? ~ ")")? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::timer))]
pub struct Timer<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub name: Identifier<'i>,
    pub offset: Option<Expression<'i>>, // first expr in parens
    pub period: Option<Expression<'i>>, // second expr in parens (optional)
}

// ============================================================================
// Action
// ============================================================================

/// action = { attribute* ~ action_origin? ~ "action" ~ identifier
///           ~ ("(" ~ expression ~ ("," ~ expression ~ ("," ~ string_lit)?)? ~ ")")?
///           ~ (":" ~ type_ref)? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::action))]
pub struct Action<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub origin: Option<ActionOrigin<'i>>,
    pub name: Identifier<'i>,
    pub min_delay: Option<Expression<'i>>,
    pub min_spacing: Option<Expression<'i>>,
    pub policy: Option<StringLit<'i>>,
    pub type_ref: Option<TypeRef<'i>>,
}

/// action_origin = { "logical" | "physical" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::action_origin))]
pub struct ActionOrigin<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub identifier: &'i str, // "logical" or "physical"
}

// ============================================================================
// Reaction
// ============================================================================

/// reaction = { attribute* ~ ("reaction" | "mutation") ~ identifier?
///            ~ "(" ~ (trigger_ref ~ ("," ~ trigger_ref)*)? ~ ")"
///            ~ ("=>" ~ var_ref ~ ("," ~ var_ref)*)?
///            ~ ("->" ~ var_ref_or_mode_transition ~ ("," ~ var_ref_or_mode_transition)*)?
///            ~ code? ~ tardy? ~ deadline? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::reaction))]
pub struct Reaction<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub name: Option<Identifier<'i>>,
    pub triggers: Vec<TriggerRef<'i>>,
    pub sources: Vec<VarRef<'i>>,                 // after "=>"
    pub effects: Vec<VarRefOrModeTransition<'i>>, // after "->"
    pub body: Option<Code<'i>>,
    pub tardy: Option<Tardy<'i>>,
    pub deadline: Option<Deadline<'i>>,
}

/// trigger_ref = { builtin_trigger_ref | var_ref }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::trigger_ref))]
pub enum TriggerRef<'i> {
    Builtin(BuiltinTriggerRef<'i>),
    Var(VarRef<'i>),
}

/// builtin_trigger_ref = { builtin_trigger }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::builtin_trigger_ref))]
pub struct BuiltinTriggerRef<'i> {
    pub trigger: BuiltinTrigger<'i>,
}

/// builtin_trigger = { "startup" | "shutdown" | "reset" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::builtin_trigger))]
pub struct BuiltinTrigger<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

/// deadline = { "deadline" ~ "(" ~ expression ~ ")" ~ code }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::deadline))]
pub struct Deadline<'i> {
    pub delay: Expression<'i>,
    pub body: Code<'i>,
}

/// tardy = { "tardy" ~ code }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::tardy))]
pub struct Tardy<'i> {
    pub body: Code<'i>,
}

// ============================================================================
// Watchdog
// ============================================================================

/// watchdog = { attribute* ~ "watchdog" ~ identifier ~ "(" ~ expression ~ ")"
///            ~ ("->" ~ var_ref_or_mode_transition ~ ("," ~ var_ref_or_mode_transition)*)?
///            ~ code }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::watchdog))]
pub struct Watchdog<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub name: Identifier<'i>,
    pub timeout: Expression<'i>,
    pub effects: Vec<VarRefOrModeTransition<'i>>,
    pub body: Code<'i>,
}

// ============================================================================
// Mode
// ============================================================================

/// mode = { "initial"? ~ "mode" ~ identifier? ~ "{" ~ mode_body_item* ~ "}" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::mode))]
pub struct Mode<'i> {
    pub is_initial: ModeInitial<'i>,
    pub name: Option<Identifier<'i>>,
    pub body: Vec<ModeBodyItem<'i>>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::mode_initial))]
pub struct ModeInitial<'i> {
    pub value: Option<Identifier<'i>>,
}
/// mode_body_item = { state_var | timer | action | watchdog | instantiation | connection | reaction }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::mode_body_item))]
pub enum ModeBodyItem<'i> {
    StateVar(StateVar<'i>),
    Timer(Timer<'i>),
    Action(Action<'i>),
    Watchdog(Watchdog<'i>),
    Instantiation(Instantiation<'i>),
    Connection(Connection<'i>),
    Reaction(Reaction<'i>),
}

// ============================================================================
// Instantiation
// ============================================================================

/// instantiation = { attribute* ~ identifier ~ "=" ~ "new" ~ width_spec? ~ identifier
///                 ~ ("<" ~ type_ref ~ ("," ~ type_ref)* ~ ">")?
///                 ~ "(" ~ (assignment ~ ("," ~ assignment)*)? ~ ")"
///                 ~ (("at" ~ host ~ ";") | ";"?) }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::instantiation))]
pub struct Instantiation<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub instance: Identifier<'i>, // LHS name
    pub width: Option<WidthSpec<'i>>,
    pub reactor: Identifier<'i>, // reactor class reference
    pub type_args: Vec<TypeRef<'i>>,
    pub assignments: Vec<Assignment<'i>>,
    pub at_host: Option<Host<'i>>,
}

// ============================================================================
// Connection
// ============================================================================

/// connection = { attribute* ~ connection_lhs ~ ("->" | physical_port) ~ var_ref ~ ("," ~ var_ref)*
///             ~ ("after" ~ expression)? ~ serializer? ~ ";"? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::connection))]
pub struct Connection<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub lhs: ConnectionLhs<'i>,
    pub physical_port: Option<PhysicalPort<'i>>,
    pub rhs: Vec<VarRef<'i>>,
    pub after: Option<Expression<'i>>,
    pub serializer: Option<Serializer<'i>>,
}

/// connection_lhs = { ("(" ~ var_ref ~ ("," ~ var_ref)* ~ ")" ~ connection_lhs_plus?) | (var_ref ~ ("," ~ var_ref)*) }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::connection_lhs))]
pub struct ConnectionLhs<'i> {
    pub ports: Vec<VarRef<'i>>,
    pub iterated: Option<ConnectionLhsIterated<'i>>, // true when written with surrounding "(" ")" and trailing "+"
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::physical_port))]
pub struct PhysicalPort<'i> {
    pub name: Identifier<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::connection_lhs_plus))]
pub struct ConnectionLhsIterated<'i> {
    pub name: Identifier<'i>,
}

/// serializer = { "serializer" ~ string_lit }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::serializer))]
pub struct Serializer<'i> {
    pub name: StringLit<'i>,
}

// ============================================================================
// Attributes
// ============================================================================

/// attribute = { "@" ~ identifier ~ ("(" ~ (attr_parm ~ ("," ~ attr_parm)* ~ ","?)? ~ ")")? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::attribute))]
pub struct Attribute<'i> {
    pub name: Identifier<'i>,
    pub params: Vec<AttrParm<'i>>,
}

/// attr_parm = { (identifier ~ "=")? ~ attr_parm_val }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::attr_parm))]
pub struct AttrParm<'i> {
    pub key: Option<Identifier<'i>>,
    pub value: AttrParmValue<'i>,
}

/// attr_parm_val = { (identifier ~ "=")? ~ (time_val | literal ) }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::attr_parm_val))]
pub enum AttrParmValue<'i> {
    Time(TimeVal<'i>),
    Literal(Literal<'i>),
}

// ============================================================================
// Variable references
// ============================================================================

/// var_ref = { interleaved_var_ref | dotted_var_ref | simple_var_ref }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::var_ref))]
pub enum VarRef<'i> {
    Interleaved(InterleavedVarRef<'i>),
    Dotted(DottedVarRef<'i>),
    Simple(SimpleVarRef<'i>),
}

/// simple_var_ref = { identifier ~ ("as" ~ identifier)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::simple_var_ref))]
pub struct SimpleVarRef<'i> {
    pub name: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// dotted_var_ref = { identifier ~ "." ~ identifier ~ ("as" ~ identifier)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::dotted_var_ref))]
pub struct DottedVarRef<'i> {
    pub container: Identifier<'i>,
    pub variable: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// interleaved_var_ref = { "interleaved" ~ "(" ~ ((identifier ~ "." ~ identifier) | identifier) ~ ")"
///                       ~ ("as" ~ identifier)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::interleaved_var_ref))]
pub struct InterleavedVarRef<'i> {
    pub container: Option<Identifier<'i>>, // present when written "a.b"
    pub variable: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// var_ref_or_mode_transition = { mode_transition_ref | var_ref }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::var_ref_or_mode_transition))]
pub enum VarRefOrModeTransition<'i> {
    Transition(ModeTransitionRef<'i>),
    Var(VarRef<'i>),
}

/// mode_transition_ref = { mode_transition ~ "(" ~ identifier ~ ")" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::mode_transition_ref))]
pub struct ModeTransitionRef<'i> {
    pub kind: ModeTransition<'i>,
    pub target: Identifier<'i>,
}

/// mode_transition = { "reset" | "history" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::mode_transition))]
pub struct ModeTransition<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

// ============================================================================
// Assignment (for instantiation parameter values)
// ============================================================================

/// assignment = { identifier ~ initializer }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::assignment))]
pub struct Assignment<'i> {
    pub param: Identifier<'i>,
    pub initializer: Initializer<'i>,
}

// ============================================================================
// Parameter
// ============================================================================

/// parameter = { attribute* ~ identifier ~ (":" ~ type_ref)? ~ initializer? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::parameter))]
pub struct Parameter<'i> {
    pub attributes: Vec<Attribute<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
    pub initializer: Option<Initializer<'i>>,
}

// ============================================================================
// Expressions
// ============================================================================

/// expression = { code_expr | braced_list_expression | bracket_list_expression
///              | parenthesis_list_expression | time_val | parameter_reference | literal_expr }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::expression))]
pub enum Expression<'i> {
    Code(CodeExpr<'i>),
    BracedList(BracedListExpression<'i>),
    BracketList(BracketListExpression<'i>),
    ParenList(ParenthesisListExpression<'i>),
    Time(TimeVal<'i>),
    ParamRef(ParameterReference<'i>),
    Literal(LiteralExpr<'i>),
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::code_expr))]
pub struct CodeExpr<'i> {
    pub code: Code<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::literal_expr))]
pub struct LiteralExpr<'i> {
    pub literal: Literal<'i>,
}

/// braced_list_expression = { "{" ~ (expression ~ ("," ~ expression)*)? ~ ","? ~ "}" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::braced_list_expression))]
pub struct BracedListExpression<'i> {
    pub items: Vec<Expression<'i>>,
}

/// bracket_list_expression = { "[" ~ (expression ~ ("," ~ expression)*)? ~ ","? ~ "]" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::bracket_list_expression))]
pub struct BracketListExpression<'i> {
    pub items: Vec<Expression<'i>>,
}

/// parenthesis_list_expression = { "(" ~ (expression ~ ("," ~ expression)*)? ~ ","? ~ ")" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::parenthesis_list_expression))]
pub struct ParenthesisListExpression<'i> {
    pub items: Vec<Expression<'i>>,
}

/// parameter_reference = { identifier }  // resolved in semantic pass
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::parameter_reference))]
pub struct ParameterReference<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Time values
// ============================================================================

/// time_val = { forever | never | time_val_variable }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::time_val))]
pub enum TimeVal<'i> {
    Forever(Forever<'i>),
    Never(Never<'i>),
    Duration(TimeDuration<'i>),
}

/// time_val_variable = { integer ~ time_unit }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::time_val_variable))]
pub struct TimeDuration<'i> {
    pub value: Integer,
    pub unit: TimeUnit<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::forever))]
pub struct Forever<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::never))]
pub struct Never<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

/// time_unit = { identifier }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::time_unit))]
pub struct TimeUnit<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Type references
// ============================================================================

/// type_ref = { time_type | generic_type | code }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::type_ref))]
pub enum TypeRef<'i> {
    Time(TimeType<'i>),
    Generic(GenericType<'i>),
    Code(Code<'i>),
}

/// time_type = { "time" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::time_type))]
pub struct TimeType<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

/// generic_type = { dotted_name ~ ("<" ~ type_ref ~ ("," ~ type_ref)* ~ ">")? ~ "*"* ~ c_style_array_spec? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::generic_type))]
pub struct GenericType<'i> {
    pub name: DottedName<'i>,
    pub type_args: Vec<TypeRef<'i>>,
    pub array_spec: Option<CStyleArraySpec>,
    // pointer depth (count of '*') is captured via span if needed
}

/// c_style_array_spec = { "[" ~ ("]" | (integer ~ "]")) }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::c_style_array_spec))]
pub struct CStyleArraySpec {
    pub size: Option<Integer>, // None means `[]` (unsized)
}

// ============================================================================
// Width specification (banks / multiports)
// ============================================================================

/// width_spec = { "[" ~ ("]" | (width_term ~ ("+" ~ width_term)*)) ~ "]" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::width_spec))]
pub struct WidthSpec<'i> {
    pub terms: Vec<WidthTerm<'i>>, // empty → `[]` (inferred)
}

/// width_term = { ("widthof(" ~ var_ref ~ ")") | code | integer | identifier }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::width_term))]
pub enum WidthTerm<'i> {
    WidthOf(VarRef<'i>),
    Code(Code<'i>),
    Integer(Integer),
    Param(Identifier<'i>),
}

// ============================================================================
// Host (for federated / deployment)
// ============================================================================

/// host = { ipv6_host | ipv4_host | named_host }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::host))]
pub enum Host<'i> {
    Ipv6(Ipv6Host<'i>),
    Ipv4(Ipv4Host<'i>),
    Named(NamedHost<'i>),
}

/// ipv4_host = { (kebab ~ "@")? ~ ipv4_addr ~ (":" ~ integer)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::ipv4_host))]
pub struct Ipv4Host<'i> {
    pub user: Option<Kebab<'i>>,
    pub addr: Ipv4Addr,
    pub port: Option<Integer>,
}

/// ipv6_host = { "[" ~ (kebab ~ "@")? ~ ipv6_addr ~ "]" ~ (":" ~ integer)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::ipv6_host))]
pub struct Ipv6Host<'i> {
    pub user: Option<Kebab<'i>>,
    pub addr: Ipv6Addr<'i>,
    pub port: Option<Integer>,
}

/// named_host = { (kebab ~ "@")? ~ host_name ~ (":" ~ integer)? }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::named_host))]
pub struct NamedHost<'i> {
    pub user: Option<Kebab<'i>>,
    pub name: HostName<'i>,
    pub port: Option<Integer>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::host_name))]
pub struct HostName<'i> {
    pub parts: Vec<Kebab<'i>>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::kebab))]
pub struct Kebab<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::ipv4_addr))]
pub struct Ipv4Addr {
    pub octets: Vec<Integer>, // always 4
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::ipv6_addr))]
pub struct Ipv6Addr<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

// ============================================================================
// Literals
// ============================================================================

/// literal = { string_lit | char_lit | signed_float | signed_int | boolean }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::literal))]
pub enum Literal<'i> {
    Str(StringLit<'i>),
    Char(CharLit<'i>),
    Float(SignedFloat),
    Int(SignedInt),
    Bool(Boolean),
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::char_lit))]
pub struct CharLit<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::signed_int))]
pub struct SignedInt {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: i64,
}

#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::signed_float))]
pub struct SignedFloat {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: f64,
}

/// boolean = { TRUE | FALSE }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::boolean))]
pub struct Boolean {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: bool,
}

// ============================================================================
// Visibility
// ============================================================================

/// visibility = { "private" | "public" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::visibility))]
pub struct Visibility<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

// ============================================================================
// Shared terminal nodes
// ============================================================================

/// identifier = @{ (ASCII_ALPHA | "_") ~ (ASCII_ALPHANUMERIC | "_")* }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::identifier))]
pub struct Identifier<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

/// integer = @{ ASCII_DIGIT+ }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::integer))]
pub struct Integer {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: u64,
}

/// dotted_name = { identifier ~ (("." | "::") ~ identifier)* }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::dotted_name))]
pub struct DottedName<'i> {
    pub parts: Vec<Identifier<'i>>,
}

/// code = { "{=" ~ body ~ "=}" }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::code))]
pub struct Code<'i> {
    pub body: Body<'i>,
}

/// body = @{ (!("=}") ~ ANY)* }
#[derive(Debug, FromPest)]
#[pest_ast(rule(Rule::body))]
pub struct Body<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

impl<'i> Body<'i> {
    pub fn as_str(&self) -> &str {
        self.span.as_str()
    }
}
