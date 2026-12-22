use crate::Rule;
use pest::Span;
use std::borrow::Cow;

fn span_into_str(span: Span) -> &str {
    span.as_str()
}

fn span_into_cow(span: Span<'_>) -> Cow<'_, str> {
    Cow::Borrowed(span.as_str())
}

fn parse_boolean(value: &str) -> bool {
    value.eq_ignore_ascii_case("true")
}

// ============================================================================
// Top-level model
// ============================================================================

/// model = { SOI ~ module_decl* ~ use_decl* ~ preamble* ~ reactor+ ~ deployment? ~ EOI }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::model))]
pub struct Model<'i> {
    pub modules: Vec<ModuleDecl<'i>>,
    pub use_decls: Vec<UseDecl<'i>>,
    pub preambles: Vec<Preamble<'i>>,
    pub reactors: Vec<Reactor<'i>>,
    pub deployment: Option<Deployment<'i>>,
    _eoi: Eoi,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::EOI))]
struct Eoi;

// ============================================================================
// Module declarations
// ============================================================================

/// module_decl = { "mod" ~ identifier ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::module_decl))]
pub struct ModuleDecl<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Import declarations
// ============================================================================

/// use_decl = { "use" ~ module_path ~ "::" ~ imported_modules ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::use_decl))]
pub struct UseDecl<'i> {
    pub path: ModulePath<'i>,
    pub modules: Vec<ImportedModule<'i>>,
}

/// module_path = { identifier ~ ("::" ~ identifier)* }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::module_path))]
pub struct ModulePath<'i> {
    pub parts: Vec<Identifier<'i>>,
}

/// imported_module = { identifier }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::imported_module))]
pub struct ImportedModule<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Preamble
// ============================================================================

/// preamble = { visibility? ~ "preamble" ~ code }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::preamble))]
pub struct Preamble<'i> {
    pub code: Code<'i>,
}

// ============================================================================
// Reactor declaration
// ============================================================================

/// reactor = { annotation* ~ "reactor" ~ identifier? ~ type_parms?
///           ~ reactor_params? ~ ("at" ~ host)? ~ ("extends" ~ identifier ~ ("," ~ identifier)*)?
///           ~ "{" ~ reactor_body_item* ~ "}" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::reactor))]
pub struct Reactor<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub name: Option<Identifier<'i>>,
    pub type_parms: Option<TypeParms<'i>>,
    pub params: Option<ReactorParams<'i>>,
    pub body: Vec<ReactorBodyItem<'i>>,
}

/// type_parms = { "<" ~ type_parm ~ ("," ~ type_parm)* ~ ">" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::type_parms))]
pub struct TypeParms<'i> {
    pub parms: Vec<TypeParm<'i>>,
}

/// type_parm = { code | type_expr }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::type_parm))]
pub enum TypeParm<'i> {
    Code(Code<'i>),
    Expr(TypeExpr<'i>),
}

/// type_expr = { identifier+ }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::type_expr))]
pub struct TypeExpr<'i> {
    pub parts: Vec<Identifier<'i>>,
}

/// reactor_params = { "(" ~ (parameter ~ ("," ~ parameter)*)? ~ ")" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::reactor_params))]
pub struct ReactorParams<'i> {
    pub params: Vec<Parameter<'i>>,
}

// ============================================================================
// Reactor body items  (the discriminated union)
// ============================================================================

/// reactor_body_item = { preamble | init | reaction | state_var | method | input_port
///                     | output_port | timer | action | connection | instantiation }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::reactor_body_item))]
pub enum ReactorBodyItem<'i> {
    Preamble(Preamble<'i>),
    Init(Init<'i>),
    StateVar(StateVar<'i>),
    Method(Method<'i>),
    InputPort(InputPort<'i>),
    OutputPort(OutputPort<'i>),
    Timer(Timer<'i>),
    Action(Action<'i>),
    Instantiation(Instantiation<'i>),
    Connection(Connection<'i>),
    Reaction(Reaction<'i>),
}

// ============================================================================
// State variable
// ============================================================================

/// state_var = { annotation* ~ "reset"? ~ "state" ~ identifier ~ (":" ~ type_ref)? ~ initializer? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::state_var))]
pub struct StateVar<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub reset: Option<Reset<'i>>, // presence of "reset" keyword
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
    pub initializer: Option<Initializer<'i>>,
}

/// state_var_reset = { "reset" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::state_var_reset))]
pub struct Reset<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

// ============================================================================
// Initializer
// ============================================================================

/// initializer = { ("=" ~ expression) }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::initializer))]
pub struct Initializer<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
    pub expr: Expression<'i>,
}

// ============================================================================
// Method
// ============================================================================

/// method = { method_const? ~ "method" ~ identifier? ~ "(" ~ (method_argument ~ ("," ~ method_argument)*)? ~ ")"
///           ~ (":" ~ type_ref)? ~ code ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::method))]
pub struct Method<'i> {
    pub is_const: Option<MethodConst<'i>>,
    pub name: Option<Identifier<'i>>,
    pub arguments: Vec<MethodArgument<'i>>,
    pub return_type: Option<TypeRef<'i>>,
    pub body: Code<'i>,
}

/// method_const = { "const" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::method_const))]
pub struct MethodConst<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}
/// method_argument = { identifier ~ (":" ~ type_ref)? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::method_argument))]
pub struct MethodArgument<'i> {
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

// ============================================================================
// Init constructor
// ============================================================================

/// init = { "init" ~ "(" ~ (method_argument ~ ("," ~ method_argument)*)? ~ ")" ~ code ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::init))]
pub struct Init<'i> {
    pub arguments: Vec<MethodArgument<'i>>,
    pub body: Code<'i>,
}

// ============================================================================
// Ports
// ============================================================================

/// input_port = { annotation* ~ input_port_mutable? ~ "input" ~ width_spec? ~ identifier ~ (":" ~ type_ref)?  ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::input_port))]
pub struct InputPort<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub is_mutable: Option<InputPortMutable<'i>>,
    pub width: Option<WidthSpec<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

/// input_port_mutable = { "mutable" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::input_port_mutable))]
pub struct InputPortMutable<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}
/// output_port = { annotation* ~ "output" ~ width_spec? ~ identifier ~ (":" ~ type_ref)? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::output_port))]
pub struct OutputPort<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub width: Option<WidthSpec<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
}

// ============================================================================
// Timer
// ============================================================================

/// timer = { annotation* ~ "timer" ~ identifier ~ ("(" ~ expression ~ ("," ~ expression)? ~ ")")? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::timer))]
pub struct Timer<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub name: Identifier<'i>,
    pub offset: Option<Expression<'i>>, // first expr in parens
    pub period: Option<Expression<'i>>, // second expr in parens (optional)
}

// ============================================================================
// Action
// ============================================================================

/// action = { annotation* ~ action_origin? ~ "action" ~ identifier
///           ~ ("(" ~ expression ~ ("," ~ expression ~ ("," ~ string_lit)?)? ~ ")")?
///           ~ (":" ~ type_ref)? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::action))]
pub struct Action<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub origin: Option<ActionOrigin<'i>>,
    pub name: Identifier<'i>,
    pub min_delay: Option<Expression<'i>>,
    pub min_spacing: Option<Expression<'i>>,
    pub policy: Option<StringLit<'i>>,
    pub type_ref: Option<TypeRef<'i>>,
}

/// action_origin = { "logical" | "physical" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::action_origin))]
pub struct ActionOrigin<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub identifier: &'i str, // "logical" or "physical"
}

// ============================================================================
// Reaction
// ============================================================================

/// reaction = { annotation* ~ ("reaction" | "mutation") ~ identifier?
///            ~ "(" ~ (trigger_ref ~ ("," ~ trigger_ref)*)? ~ ")"
///            ~ observers?
///            ~ effects?
///            ~ code? ~ tardy? ~ deadline? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::reaction))]
pub struct Reaction<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub name: Option<Identifier<'i>>,
    pub sources: Vec<TriggerRef<'i>>,
    pub observers: Option<ReactionObserver<'i>>, // after "=>"
    pub effects: Option<ReactionEffects<'i>>,    // after "->"
    pub body: Option<Code<'i>>,
    pub tardy: Option<Tardy<'i>>,
    pub deadline: Option<Deadline<'i>>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::observers))]
pub struct ReactionObserver<'i> {
    pub value: Vec<VarRef<'i>>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::effects))]
pub struct ReactionEffects<'i> {
    pub value: Vec<VarRef<'i>>,
}

/// trigger_ref = { builtin_trigger_ref | var_ref }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::trigger_ref))]
pub enum TriggerRef<'i> {
    Builtin(BuiltinTriggerRef<'i>),
    Var(VarRef<'i>),
}

/// builtin_trigger_ref = { builtin_trigger }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::builtin_trigger_ref))]
pub struct BuiltinTriggerRef<'i> {
    pub trigger: BuiltinTrigger<'i>,
}

/// builtin_trigger = { "startup" | "shutdown" | "reset" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::builtin_trigger))]
pub struct BuiltinTrigger<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

/// deadline = { "deadline" ~ "(" ~ expression ~ ")" ~ code }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::deadline))]
pub struct Deadline<'i> {
    pub delay: Expression<'i>,
    pub body: Code<'i>,
}

/// tardy = { "tardy" ~ code }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::tardy))]
pub struct Tardy<'i> {
    pub body: Code<'i>,
}

// ============================================================================
// Instantiation
// ============================================================================

/// instantiation = {
//     annotation*
//     ~ "instance"
//     ~ width_spec?
//     ~ identifier
//     ~ ":"
//     ~ identifier
//     ~ "="
//     ~ identifier
//     ~ "("
//     ~ (assignment ~ ("," ~ assignment)*)?
//     ~ ")"
//     ~ ";"?
// }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::instantiation))]
pub struct Instantiation<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub width: Option<WidthSpec<'i>>,
    pub instance: Identifier<'i>,    // LHS name
    pub reactor: Identifier<'i>,     // type name after ':'
    pub constructor: Identifier<'i>, // constructor name after '='
    pub type_args: Vec<TypeRef<'i>>,
    pub assignments: Vec<Assignment<'i>>,
}

// ============================================================================
// Connection
// ============================================================================

/// connection = { annotation* ~ connection_lhs ~ ("->" | physical_port) ~ var_ref ~ ("," ~ var_ref)*
///             ~ ("after" ~ connection_delay)? ~ ";"? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::connection))]
pub struct Connection<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub lhs: ConnectionLhs<'i>,
    pub physical_port: Option<PhysicalPort<'i>>,
    pub rhs: Vec<VarRef<'i>>,
    pub after: Option<ConnectionDelay<'i>>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::connection_delay))]
pub struct ConnectionDelay<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
    pub expression: Expression<'i>,
}

/// connection_lhs = { ("(" ~ var_ref ~ ("," ~ var_ref)* ~ ")" ~ connection_lhs_plus?) | (var_ref ~ ("," ~ var_ref)*) }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::connection_lhs))]
pub struct ConnectionLhs<'i> {
    pub ports: Vec<VarRef<'i>>,
    pub iterated: Option<ConnectionLhsIterated<'i>>, // true when written with surrounding "(" ")" and trailing "+"
}

/// physical_port = { "~>" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::physical_port))]
pub struct PhysicalPort<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub op: &'i str,
}

/// connection_lhs_plus = { "+" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::connection_lhs_plus))]
pub struct ConnectionLhsIterated<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

// ============================================================================
// Annotations
// ============================================================================

/// annotation = { "@" ~ identifier ~ ("(" ~ (attr_parm ~ ("," ~ attr_parm)* ~ ","?)? ~ ")")? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::annotation))]
pub struct Annotation<'i> {
    pub name: Identifier<'i>,
    pub params: Vec<AttrParm<'i>>,
}

/// attr_parm = { (identifier ~ "=")? ~ attr_parm_val }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::attr_parm))]
pub struct AttrParm<'i> {
    pub key: Option<Identifier<'i>>,
    pub value: AttrParmValue<'i>,
}

/// attr_parm_val = { (identifier ~ "=")? ~ (time_val | literal ) }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::attr_parm_val))]
pub enum AttrParmValue<'i> {
    Time(TimeVal<'i>),
    Literal(Literal<'i>),
}

// ============================================================================
// Variable references
// ============================================================================

/// var_ref = { interleaved_var_ref | dotted_var_ref | simple_var_ref }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::var_ref))]
pub enum VarRef<'i> {
    Interleaved(InterleavedVarRef<'i>),
    Dotted(DottedVarRef<'i>),
    Simple(SimpleVarRef<'i>),
}

/// simple_var_ref = { identifier ~ ("as" ~ identifier)? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::simple_var_ref))]
pub struct SimpleVarRef<'i> {
    pub name: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// dotted_var_ref = { identifier ~ "." ~ identifier ~ ("as" ~ identifier)? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::dotted_var_ref))]
pub struct DottedVarRef<'i> {
    pub container: Identifier<'i>,
    pub variable: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

/// interleaved_var_ref = { "interleaved" ~ "(" ~ ((identifier ~ "." ~ identifier) | identifier) ~ ")"
///                       ~ ("as" ~ identifier)? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::interleaved_var_ref))]
pub struct InterleavedVarRef<'i> {
    pub container: Option<Identifier<'i>>, // present when written "a.b"
    pub variable: Identifier<'i>,
    pub alias: Option<Identifier<'i>>,
}

// ============================================================================
// Assignment (for instantiation parameter values)
// ============================================================================

/// assignment = { identifier ~ initializer }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::assignment))]
pub struct Assignment<'i> {
    pub param: Identifier<'i>,
    pub initializer: Initializer<'i>,
}

// ============================================================================
// Parameter
// ============================================================================

/// parameter = { annotation* ~ identifier ~ (":" ~ type_ref)? ~ initializer? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::parameter))]
pub struct Parameter<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub name: Identifier<'i>,
    pub type_ref: Option<TypeRef<'i>>,
    pub initializer: Option<Initializer<'i>>,
}

// ============================================================================
// Expressions
// ============================================================================

/// expression = { code_expr | time_val | parameter_reference | literal_expr }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::expression))]
pub enum Expression<'i> {
    Code(CodeExpr<'i>),
    Time(TimeVal<'i>),
    ParamRef(ParameterReference<'i>),
    Literal(LiteralExpr<'i>),
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::code_expr))]
pub struct CodeExpr<'i> {
    pub code: Code<'i>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::literal_expr))]
pub struct LiteralExpr<'i> {
    pub literal: Literal<'i>,
}

/// parameter_reference = { identifier }  // resolved in semantic pass
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::parameter_reference))]
pub struct ParameterReference<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Time values
// ============================================================================

/// time_val = { forever | never | time_val_variable }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::time_val))]
pub enum TimeVal<'i> {
    Forever(Forever<'i>),
    Never(Never<'i>),
    Duration(TimeDuration<'i>),
}

/// time_val_variable = { integer ~ time_unit }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::time_val_variable))]
pub struct TimeDuration<'i> {
    pub value: Integer,
    pub unit: TimeUnit<'i>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::forever))]
pub struct Forever<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::never))]
pub struct Never<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

/// time_unit = { identifier }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::time_unit))]
pub struct TimeUnit<'i> {
    pub name: Identifier<'i>,
}

// ============================================================================
// Type references
// ============================================================================

/// type_ref = { time_type | generic_type | code }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::type_ref))]
pub enum TypeRef<'i> {
    Time(TimeType<'i>),
    Generic(GenericType<'i>),
    Code(Code<'i>),
}

/// time_type = { "time" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::time_type))]
pub struct TimeType<'i> {
    #[pest_ast(outer(with(span_into_str)))]
    pub value: &'i str,
}

/// generic_type = { dotted_name ~ ("<" ~ type_ref ~ ("," ~ type_ref)* ~ ">")? ~ pointer_marker* ~ c_style_array_spec? }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::generic_type))]
pub struct GenericType<'i> {
    pub name: DottedName<'i>,
    pub type_args: Vec<TypeRef<'i>>,
    pub pointers: Vec<PointerMarker<'i>>,
    pub array_spec: Option<CStyleArraySpec>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::pointer_marker))]
pub struct PointerMarker<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

/// c_style_array_spec = { "[" ~ ("]" | (integer ~ "]")) }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::c_style_array_spec))]
pub struct CStyleArraySpec {
    pub size: Option<Integer>, // None means `[]` (unsized)
}

// ============================================================================
// Width specification (banks / multiports)
// ============================================================================

/// width_spec = { "[" ~ ("]" | (width_term ~ ("+" ~ width_term)*)) ~ "]" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::width_spec))]
pub struct WidthSpec<'i> {
    pub terms: Vec<WidthTerm<'i>>, // empty → `[]` (inferred)
}

/// width_term = { ("widthof(" ~ var_ref ~ ")") | code | integer | identifier }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::width_term))]
pub enum WidthTerm<'i> {
    WidthOf(VarRef<'i>),
    Code(Code<'i>),
    Integer(Integer),
    Param(Identifier<'i>),
}

// ============================================================================
// Literals
// ============================================================================

/// literal = { string_lit | char_lit | signed_float | signed_int | boolean }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::literal))]
pub enum Literal<'i> {
    Str(StringLit<'i>),
    Char(CharLit<'i>),
    Float(SignedFloat),
    Int(SignedInt),
    Bool(Boolean),
}

/// string_lit = @{ ... }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::string_lit))]
pub struct StringLit<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::char_lit))]
pub struct CharLit<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::signed_int))]
pub struct SignedInt {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: i64,
}

#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::signed_float))]
pub struct SignedFloat {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: f64,
}

/// boolean = { TRUE | FALSE }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::boolean))]
pub struct Boolean {
    #[pest_ast(outer(with(span_into_str), with(parse_boolean)))]
    pub value: bool,
}

// ============================================================================
// Shared terminal nodes
// ============================================================================

/// identifier = @{ (ASCII_ALPHA | "_") ~ (ASCII_ALPHANUMERIC | "_")* }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::identifier))]
pub struct Identifier<'i> {
    #[pest_ast(outer())]
    pub span: Span<'i>,
    /// Borrowed from the source; elaboration may create owned names.
    #[pest_ast(outer(with(span_into_cow)))]
    pub value: Cow<'i, str>,
}

/// integer = @{ ASCII_DIGIT+ }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::integer))]
pub struct Integer {
    #[pest_ast(outer(with(span_into_str), with(str::parse), with(Result::unwrap)))]
    pub value: u64,
}

/// dotted_name = { identifier ~ (("." | "::") ~ identifier)* }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::dotted_name))]
pub struct DottedName<'i> {
    pub parts: Vec<Identifier<'i>>,
}

/// code = { "{=" ~ body ~ "=}" }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::code))]
pub struct Code<'i> {
    pub body: Body<'i>,
}

/// body = @{ (!("=}") ~ ANY)* }
#[derive(Debug, Clone, FromPest)]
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

// ============================================================================
// Deployment body items  (the discriminated union)
// ============================================================================

/// deployment_body_item =  { instantiation | connection }
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::deployment_body_item))]
pub enum DeploymentBodyItem<'i> {
    Instantiation(Instantiation<'i>),
    Connection(Connection<'i>),
}

// ============================================================================
// Deployment declaration
// ============================================================================
#[derive(Debug, Clone, FromPest)]
#[pest_ast(rule(Rule::deployment))]
pub struct Deployment<'i> {
    pub annotations: Vec<Annotation<'i>>,
    pub name: Option<Identifier<'i>>,
    pub body: Vec<DeploymentBodyItem<'i>>,
}

// ============================================================================
// Lookups shared by validation, elaboration and emission
// ============================================================================

/// A port declaration of a reactor, read the same way for inputs and outputs.
pub struct PortRef<'a, 'i> {
    pub name: &'a Identifier<'i>,
    pub width: Option<&'a WidthSpec<'i>>,
    pub type_ref: Option<&'a TypeRef<'i>>,
}

impl<'i> Model<'i> {
    /// The reactor definition with the given name.
    pub fn reactor(&self, name: &str) -> Option<&Reactor<'i>> {
        self.reactors
            .iter()
            .find(|r| r.name.as_ref().is_some_and(|n| n.value == name))
    }

    /// Output or input ports of the reactor an instance refers to, in
    /// declaration order. Empty when the reactor is unknown.
    pub fn instance_ports(
        &self,
        instance: &Instantiation<'_>,
        output: bool,
    ) -> Vec<PortRef<'_, 'i>> {
        self.reactor(&instance.reactor.value)
            .map(|r| r.ports(output))
            .unwrap_or_default()
    }
}

impl<'i> Reactor<'i> {
    pub fn ports(&self, output: bool) -> Vec<PortRef<'_, 'i>> {
        self.body
            .iter()
            .filter_map(|b| match b {
                ReactorBodyItem::OutputPort(p) if output => Some(PortRef {
                    name: &p.name,
                    width: p.width.as_ref(),
                    type_ref: p.type_ref.as_ref(),
                }),
                ReactorBodyItem::InputPort(p) if !output => Some(PortRef {
                    name: &p.name,
                    width: p.width.as_ref(),
                    type_ref: p.type_ref.as_ref(),
                }),
                _ => None,
            })
            .collect()
    }
}

impl Identifier<'_> {
    /// Names created by elaboration differ from the source text they point to,
    /// e.g. `x_0` generated from the bank `x`.
    pub fn is_generated(&self) -> bool {
        self.value != self.span.as_str()
    }
}

pub mod dump;
