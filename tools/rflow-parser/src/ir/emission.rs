use crate::ast::{
    Action, ActionOrigin, Assignment, Connection, Expression, Identifier as AstIdent, ImportDecl,
    Initializer, InputPort, Instantiation, Literal, Model, OutputPort, Parameter, Preamble,
    Reaction, Reactor, ReactorBodyItem, StateVar, TimeVal, Timer, TypeRef, VarRef,
};

use melior::{
    dialect::{arith, llvm, DialectRegistry},
    ir::{
        attribute::{
            ArrayAttribute, Attribute, BoolAttribute, DenseI32ArrayAttribute, DictionaryAttribute,
            FlatSymbolRefAttribute, FloatAttribute, IntegerAttribute, StringAttribute,
            TypeAttribute,
        },
        operation::OperationBuilder,
        r#type::{FunctionType, IntegerType, MemRefType},
        Block, BlockLike, BlockRef, Identifier, Location, Module, Operation, Region, RegionLike,
        Type, Value,
    },
    utility::register_all_dialects,
    Context,
};

melior::dialect! {
    name: "rflow",
    files: ["../../include/rflow-mlir/Dialect/RFlow/IR/RFlowOps.td"],
    include_directories: ["../../include/rflow-mlir/Dialect/RFlow/IR/", "../../include/"],
    include_directory_env_vars: ["LLVM_INCLUDE_DIR"],
}

pub trait EmitMLIR {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i>;
}

impl<'a> EmitMLIR for Reactor<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, _: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self.name.as_ref().map(|id| id.value).unwrap_or("");

        let mut input_types: Vec<Type<'i>> = vec![];
        let mut output_types: Vec<Type<'i>> = vec![];
        let mut input_locs: Vec<Location<'i>> = vec![];
        let mut output_locs: Vec<Location<'i>> = vec![];
        let mut input_name_attrs: Vec<Attribute<'i>> = vec![];
        let mut output_name_attrs: Vec<Attribute<'i>> = vec![];

        for item in &self.body {
            match item {
                ReactorBodyItem::InputPort(p) => {
                    input_types.push(
                        Type::parse(
                            ctx,
                            &format!("!rflow.input<{}>", type_ref_to_mlir(p.type_ref.as_ref())),
                        )
                        .expect("valid rflow.input type syntax"),
                    );
                    input_locs.push(Location::name(ctx, p.name.value, Location::unknown(ctx)));
                    input_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                }
                ReactorBodyItem::OutputPort(p) => {
                    output_types.push(
                        Type::parse(
                            ctx,
                            &format!("!rflow.output<{}>", type_ref_to_mlir(p.type_ref.as_ref())),
                        )
                        .expect("valid rflow.output type syntax"),
                    );
                    output_locs.push(Location::name(ctx, p.name.value, Location::unknown(ctx)));
                    output_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                }
                _ => {}
            }
        }

        let input_names_attr = ArrayAttribute::new(ctx, &input_name_attrs);
        let output_names_attr = ArrayAttribute::new(ctx, &output_name_attrs);

        // FunctionType::new takes inputs and results as &[Type].
        let function_type = FunctionType::new(ctx, &input_types, &output_types);

        // Block args = inputs concatenated with outputs, each with its own NamedLocation
        // carrying the port name, in the same order as the names below.
        let block_arg_types: Vec<(Type<'i>, Location<'i>)> = input_types
            .iter()
            .copied()
            .zip(input_locs.iter().copied())
            .chain(
                output_types
                    .iter()
                    .copied()
                    .zip(output_locs.iter().copied()),
            )
            .collect();

        let region = Region::new();
        let block = Block::new(&block_arg_types);

        let function_type_attr: TypeAttribute = TypeAttribute::new(function_type.into()).into();

        for item in &self.body {
            match item {
                ReactorBodyItem::StateVar(s) => {
                    let op = s.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                ReactorBodyItem::Action(a) => {
                    let op = a.emit_mlir(ctx, None);
                    block.append_operation(op);
                }
                _ => {}
            }
        }

        /*if let Some(params) = &self.params {
            for p in &params.params {
                let op = emit_parameter(ctx, p);
                block.append_operation(op);
            }
        }*/
        region.append_block(block);
        rflow::reactor(
            &ctx,
            region,
            StringAttribute::new(ctx, &name),
            function_type_attr,
            input_names_attr,
            output_names_attr,
            loc,
        )
        .into()
    }
}

impl<'a> EmitMLIR for StateVar<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let i32_type = IntegerType::new(ctx, 64).into();
        let op = llvm::poison(i32_type, loc);
        let res_type = Type::parse(ctx, type_ref_to_mlir(self.type_ref.as_ref()).as_str())
            .expect("invalid type found for state");
        use crate::ast::{Expression::*, Literal::*, TimeVal::*};

        match &self.initializer {
            Some(s) => {
                let expression_value = match &s.expr {
                    Literal(le) => {
                        let literal_value = match &le.literal {
                            Int(i) => arith::constant(
                                ctx,
                                IntegerAttribute::new(IntegerType::new(ctx, 64).into(), i.value)
                                    .into(),
                                loc,
                            ),
                            Float(f) => arith::constant(
                                ctx,
                                FloatAttribute::new(ctx, Type::float64(ctx), f.value).into(),
                                loc,
                            ),
                            Bool(b) => {
                                arith::constant(ctx, BoolAttribute::new(ctx, b.value).into(), loc)
                            }
                            Str(s) => arith::constant(
                                ctx,
                                StringAttribute::new(ctx, s.span.as_str()).into(),
                                loc,
                            ),
                            Char(c) => arith::constant(
                                ctx,
                                StringAttribute::new(ctx, c.span.as_str()).into(),
                                loc,
                            ),
                        };
                        block
                            .expect("statevar : block required to be passed for emit_mlir")
                            .append_operation(literal_value)
                            .result(0)
                            .unwrap()
                            .into()
                    }
                    Time(_) => panic!("Time is Unhandled for State Variables"),
                    Code(_) => panic!("Code is Unhandled for State Variables"),
                    ParamRef(_) => panic!("References are unhandled for State Variables"),
                };
                rflow::state(
                    &ctx,
                    Type::parse(ctx, type_ref_to_mlir(self.type_ref.as_ref()).as_str())
                        .expect("Expected Valid Type for State Variable"),
                    expression_value,
                    Location::name(ctx, self.name.value, Location::unknown(ctx)),
                )
                .into()
            }
            None => {
                let op = llvm::poison(res_type, loc);
                let inserted_op = block
                    .expect("statevar : block required to be passed for emit_mlir")
                    .append_operation(op)
                    .result(0)
                    .unwrap()
                    .into();
                rflow::state(
                    &ctx,
                    Type::parse(ctx, type_ref_to_mlir(self.type_ref.as_ref()).as_str())
                        .expect("Expected Valid Type for State Variable"),
                    inserted_op,
                    Location::name(ctx, self.name.value, Location::unknown(ctx)),
                )
                .into()
            }
        }
    }
}

impl<'a> EmitMLIR for Action<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        use crate::ast::{Expression::*, Literal::*, TimeVal::*};
        let mut action = rflow::action(
            &ctx,
            Type::parse(ctx, "!rflow.action").expect("Expected Valid Type for Action"),
            Location::name(ctx, self.name.value, Location::unknown(ctx)),
        );
        if self.origin.as_ref().unwrap().identifier == "logical" {
            action.set_is_logical(Attribute::unit(&ctx));
        }

        if let Some(expr) = self.min_delay.as_ref() {
            match &expr {
                Literal(le) => {
                    let literal_value = match &le.literal {
                        Int(i) => {
                            action.set_min_delay(IntegerAttribute::new(
                                IntegerType::new(ctx, 64).into(),
                                i.value,
                            ));
                        }
                        _ => {
                            panic!("Unhandled Value for Minimum Delay!");
                        }
                    };
                }
                _ => {
                    panic!("Unhandled Value for Minimum Delay!");
                }
            };
        }
        action.into()
    }
}

impl<'a> EmitMLIR for Instantiation<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, _block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::name(ctx, self.instance.value, Location::unknown(ctx));

        let mut instance = rflow::instance(
            ctx,
            FlatSymbolRefAttribute::new(ctx, self.reactor.value),
            StringAttribute::new(ctx, self.instance.value).into(),
            loc,
        );

        if !self.assignments.is_empty() {
            let entries: Vec<_> = self
                .assignments
                .iter()
                .map(|assignment| {
                    (
                        Identifier::new(ctx, assignment.param.value),
                        instantiation_expr_to_attribute(ctx, &assignment.initializer.expr),
                    )
                })
                .collect();
            instance.set_parameters(DictionaryAttribute::new(ctx, &entries).into());
        }

        for attr in &self.attributes {
            let name = attr.name.value;
            let str_val = attr.params.first().and_then(|p| match &p.value {
                crate::ast::AttrParmValue::Literal(crate::ast::Literal::Str(s)) => {
                    Some(s.span.as_str())
                }
                _ => None,
            });
            let int_val = attr.params.first().and_then(|p| match &p.value {
                crate::ast::AttrParmValue::Literal(crate::ast::Literal::Int(i)) => Some(i.value),
                _ => None,
            });
            match name {
                "platform" => {
                    if let Some(s) = str_val {
                        instance.set_platform(StringAttribute::new(ctx, s));
                    }
                }
                "logging" => {
                    if let Some(s) = str_val {
                        instance.set_logging(StringAttribute::new(ctx, s));
                    }
                }
                "joining_policy" => {
                    if let Some(s) = str_val {
                        instance.set_joining_policy(StringAttribute::new(ctx, s));
                    }
                }
                "interface_tcp" => {
                    if let Some(s) = str_val {
                        instance.set_interface_tcp(StringAttribute::new(ctx, s));
                    }
                }
                "interface_uart" => {
                    if let Some(s) = str_val {
                        instance.set_interface_uart(StringAttribute::new(ctx, s));
                    }
                }
                "interface_coap" => {
                    if let Some(s) = str_val {
                        instance.set_interface_coap(StringAttribute::new(ctx, s));
                    }
                }
                "interface_custom" => {
                    if let Some(s) = str_val {
                        instance.set_interface_custom(StringAttribute::new(ctx, s));
                    }
                }
                "interface_s4noc" => {
                    if let Some(i) = int_val {
                        instance.set_interface_s_4_noc(IntegerAttribute::new(
                            IntegerType::new(ctx, 64).into(),
                            i,
                        ));
                    }
                }
                _ => {}
            }
        }

        instance.into()
    }
}

fn instantiation_expr_to_attribute<'i>(
    ctx: &'i Context,
    expr: &crate::ast::Expression<'_>,
) -> melior::ir::Attribute<'i> {
    match expr {
        crate::ast::Expression::Literal(le) => match &le.literal {
            crate::ast::Literal::Int(i) => {
                IntegerAttribute::new(IntegerType::new(ctx, 64).into(), i.value).into()
            }
            crate::ast::Literal::Float(f) => {
                FloatAttribute::new(ctx, Type::float64(ctx), f.value).into()
            }
            crate::ast::Literal::Bool(b) => BoolAttribute::new(ctx, b.value).into(),
            crate::ast::Literal::Str(s) => StringAttribute::new(ctx, s.span.as_str()).into(),
            crate::ast::Literal::Char(c) => StringAttribute::new(ctx, c.span.as_str()).into(),
        },
        crate::ast::Expression::Code(ce) => StringAttribute::new(ctx, ce.code.body.as_str()).into(),
        crate::ast::Expression::Time(tv) => {
            StringAttribute::new(ctx, time_val_to_str(tv).as_str()).into()
        }
        crate::ast::Expression::ParamRef(pr) => panic!(
            "instantiation parameter '{}' references another parameter; cross-reactor \
             resolution is not performed during AST emission",
            pr.name.value
        ),
    }
}

impl EmitMLIR for Connection<'_> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        todo!()
    }
}

/*
impl EmitMLIR for Deployment {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self.name.as_ref().map(|id| id.value).unwrap_or("");

        let region = Region::new();
        let block = Block::new(&block_arg_types);

        let function_type_attr: TypeAttribute = TypeAttribute::new(function_type.into()).into();

        for item in &self.body {
            match item {
                ReactorBodyItem::Instantiation(instantiation) => {
                    let op = instantiation.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                ReactorBodyItem::Connection(connection) => {
                    let op = connection.emit_mlir(ctx, None);
                    block.append_operation(op);
                }
                _ => {}
            }
        }

        region.append_block(block);
        rflow::deployment(
            &ctx,
            region,
            StringAttribute::new(ctx, &name),
            function_type_attr,
            loc,
        )
            .into()
    }
}
*/

fn type_ref_to_mlir(ty: Option<&TypeRef<'_>>) -> String {
    match ty {
        None => "i32".to_string(),
        Some(TypeRef::Time(_)) => "i64".to_string(),
        Some(TypeRef::Code(c)) => c.body.as_str().trim().to_string(),
        Some(TypeRef::Generic(g)) => {
            let base: Vec<&str> = g.name.parts.iter().map(|id| id.value).collect();
            let base_str = base.join("::");
            if g.type_args.is_empty() {
                lf_primitive_to_mlir_type(&base_str)
            } else {
                let args: Vec<String> = g
                    .type_args
                    .iter()
                    .map(|a| type_ref_to_mlir(Some(a)))
                    .collect();
                format!(
                    "{}<{}>",
                    lf_primitive_to_mlir_type(&base_str),
                    args.join(", ")
                )
            }
        }
    }
}

fn lf_primitive_to_mlir_type(name: &str) -> String {
    match name {
        "int" | "int32_t" | "i32" => "i32",
        "uint32_t" | "u32" => "i32",
        "int64_t" | "i64" | "long" | "size_t" => "i64",
        //TODO: size_t To be later changed to check processor type
        "uint64_t" | "u64" => "i64",
        "float" | "f32" => "f32",
        "double" | "f64" => "f64",
        "bool" | "i1" => "i1",
        "char" | "i8" => "i8",
        other => other,
    }
    .to_string()
}

fn expression_to_str(expr: &Expression<'_>) -> String {
    use crate::ast::{Expression::*, Literal::*, TimeVal::*};
    match expr {
        Time(tv) => time_val_to_str(tv),
        Literal(le) => match &le.literal {
            Int(i) => i.value.to_string(),
            Float(f) => f.value.to_string(),
            Bool(b) => b.value.to_string(),
            Str(s) => s.span.as_str().to_string(),
            Char(c) => c.span.as_str().to_string(),
        },
        Code(ce) => ce.code.body.as_str().trim().to_string(),
        ParamRef(pr) => pr.name.value.to_string(),
    }
}

fn time_val_to_str(tv: &TimeVal<'_>) -> String {
    use crate::ast::TimeVal::*;
    match tv {
        Forever(f) => f.value.to_string(),
        Never(n) => n.value.to_string(),
        Duration(d) => format!("{} {}", d.value.value, d.unit.name.value),
    }
}

fn var_ref_to_str(vr: &VarRef<'_>) -> String {
    use crate::ast::VarRef::*;
    match vr {
        Simple(s) => {
            let alias = s
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("{}{}", s.name.value, alias)
        }
        Dotted(d) => {
            let alias = d
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("{}.{}{}", d.container.value, d.variable.value, alias)
        }
        Interleaved(iv) => {
            let base = iv
                .container
                .as_ref()
                .map(|c| format!("{}.{}", c.value, iv.variable.value))
                .unwrap_or_else(|| iv.variable.value.to_string());
            let alias = iv
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("interleaved({}){}", base, alias)
        }
    }
}

fn trigger_ref_to_str(tr: &crate::ast::TriggerRef<'_>) -> String {
    use crate::ast::TriggerRef::*;
    match tr {
        Builtin(b) => b.trigger.span.as_str().to_string(),
        Var(v) => var_ref_to_str(v),
    }
}

fn attr_parm_val_to_str(val: &crate::ast::AttrParmValue<'_>) -> String {
    use crate::ast::AttrParmValue::*;
    match val {
        Time(tv) => time_val_to_str(tv),
        Literal(lit) => {
            use crate::ast::Literal::*;
            match lit {
                Int(i) => i.value.to_string(),
                Float(f) => f.value.to_string(),
                Bool(b) => b.value.to_string(),
                Str(s) => s.span.as_str().to_string(),
                Char(c) => c.span.as_str().to_string(),
            }
        }
    }
}
