mod emission;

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

use crate::ast::{
    Action, ActionOrigin, Connection, Expression, Identifier as AstIdent, ImportDecl, InputPort,
    Instantiation, Model, OutputPort, Parameter, Preamble, Reaction, Reactor, ReactorBodyItem,
    ReactorModifier, StateVar, TimeVal, Timer, TypeRef, VarRef,
};

melior::dialect! {
    name: "rflow",
    files: ["../../include/rflow-mlir/Dialect/RFlow/IR/RFlowOps.td"],
    include_directories: ["../../include/rflow-mlir/Dialect/RFlow/IR/","../../include/"],
    include_directory_env_vars: ["LLVM_INCLUDE_DIR"],
}

use crate::ir::rflow::ReactorOperation;

pub fn get_context() -> Context {
    let registry = DialectRegistry::new();
    register_all_dialects(&registry);
    let context = Context::new();
    context.append_dialect_registry(&registry);
    context.load_all_available_dialects();
    context.set_allow_unregistered_dialects(true);
    context
}

pub fn model_to_mlir<'i>(model: &Model<'i>, context: &'i Context) -> Module<'i> {
    let loc = Location::unknown(&context);
    let module = Module::new(loc);

    let mut deployment: Option<&Reactor<'i>> = None;

    for reactor in &model.reactors {
        let is_deployment = reactor
            .modifiers
            .as_ref()
            .map(|m| m.span.trim() == "deployment")
            .unwrap_or(false);

        if is_deployment {
            deployment = Some(reactor);
        } else {
            let op = emit_reactor(&context, reactor);
            module.body().append_operation(op.into());
        }
    }

    if let Some(dep) = deployment {
        let op = emit_deployment(&context, dep);
        module.body().append_operation(op);
    }

    module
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
