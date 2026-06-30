use crate::ast::{
    Action, ActionOrigin, Connection, Expression, Identifier as AstIdent, ImportDecl, InputPort,
    Instantiation, Model, OutputPort, Parameter, Preamble, Reaction, Reactor, ReactorBodyItem,
    ReactorModifier, StateVar, TimeVal, Timer, TypeRef, VarRef,
};

use melior::{
    dialect::{arith, DialectRegistry},
    ir::{
        attribute::{
            ArrayAttribute, Attribute, DenseI32ArrayAttribute, FlatSymbolRefAttribute,
            IntegerAttribute, StringAttribute, TypeAttribute,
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
    include_directories: ["../../include/rflow-mlir/Dialect/RFlow/IR/","../../include/"],
    include_directory_env_vars: ["LLVM_INCLUDE_DIR"],
}

use crate::ir::emission::rflow::ReactorOperation;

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
        /*
        for item in &self.body {
            match item {
                ReactorBodyItem::InputPort(_) | ReactorBodyItem::OutputPort(_) => {}
                ReactorBodyItem::Timer(t) => {
                    let op = emit_timer(ctx, t);
                    block.append_operation(op);
                }
                ReactorBodyItem::StateVar(s) => {
                    let op = emit_state_var(ctx, s);
                    block.append_operation(op);
                }
                ReactorBodyItem::Action(a) => {
                    let op = emit_action(ctx, a);
                    block.append_operation(op);
                }
                ReactorBodyItem::Reaction(r) => {
                    let op = emit_reaction(ctx, r);
                    block.append_operation(op);
                }
                ReactorBodyItem::Instantiation(inst) => {
                    let op = emit_instantiation(ctx, inst);
                    block.append_operation(op);
                }
                ReactorBodyItem::Connection(c) => {
                    let op = emit_connection(ctx, c);
                    block.append_operation(op);
                }
                _ => {}
            }
        }

        if let Some(params) = &self.params {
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
        let ty = type_ref_to_mlir(self.type_ref.as_ref());
        let init = self
            .initializer
            .as_ref()
            .map(|i| initializer_to_str(i))
            .unwrap_or_default();

        OperationBuilder::new("rflow.state", loc)
            .add_attributes(&[
                (
                    Identifier::new(ctx, "sym_name"),
                    StringAttribute::new(ctx, self.name.value).into(),
                ),
                (
                    Identifier::new(ctx, "type"),
                    StringAttribute::new(ctx, &ty).into(),
                ),
                (
                    Identifier::new(ctx, "init"),
                    StringAttribute::new(ctx, &init).into(),
                ),
            ])
            .build()
            .expect("rflow.state build failed")
    }
}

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

fn initializer_to_str(init: &crate::ast::Initializer<'_>) -> String {
    use crate::ast::Initializer::*;
    match init {
        Assign(e) => expression_to_str(e),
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
