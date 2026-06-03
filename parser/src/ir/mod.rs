
use melior::{
    Context,
    dialect::{arith, DialectRegistry},
    ir::{
        attribute::{
            DenseI32ArrayAttribute, FlatSymbolRefAttribute, IntegerAttribute,
            StringAttribute, TypeAttribute,
        },
        r#type::{FunctionType, IntegerType, MemRefType},
        Block, BlockRef,BlockLike, Identifier, Location, Module, Operation, operation::OperationBuilder, Region,
        RegionLike, Value,
    },
    utility::register_all_dialects,
};

use crate::ast::{
    Action, ActionOrigin, Connection, Expression, Identifier as AstIdent, ImportDecl,
    InputPort, Instantiation, Model, OutputPort, Parameter, Preamble, Reaction,
    Reactor, ReactorBodyItem, ReactorModifier, StateVar, Timer, TimeVal, TypeRef,
    VarRef,
};


pub fn get_context() -> Context {
    let registry = DialectRegistry::new();
    register_all_dialects(&registry);
    let context = Context::new();
    context.append_dialect_registry(&registry);
    context.load_all_available_dialects();
    context.set_allow_unregistered_dialects(true);
    context
}

pub fn model_to_mlir<'i>(model: &Model<'i>,context: &'i Context) -> Module<'i> {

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
            module.body().append_operation(op);
        }
    }

    if let Some(dep) = deployment {
        let op = emit_deployment(&context, dep);
        module.body().append_operation(op);
    }

    module
}

fn emit_reactor<'i>(ctx: &'i Context, reactor: &Reactor<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);
    let name = reactor
        .name
        .as_ref()
        .map_or_else(
            || "rflow.reactor".to_string(),
            |id| format!("rflow.reactor @{}", id.value),
        );
    let mut input_names: Vec<&str> = vec![];
    let mut input_types: Vec<String> = vec![];
    let mut output_names: Vec<&str> = vec![];
    let mut output_types: Vec<String> = vec![];

    for item in &reactor.body {
        match item {
            ReactorBodyItem::InputPort(p) => {
                input_names.push(p.name.value);
                input_types.push(format!(
                    "!rflow.input<{}>",
                    type_ref_to_mlir(p.type_ref.as_ref())
                ));
            }
            ReactorBodyItem::OutputPort(p) => {
                output_names.push(p.name.value);
                output_types.push(format!(
                    "!rflow.output<{}>",
                    type_ref_to_mlir(p.type_ref.as_ref())
                ));
            }
            _ => {}
        }
    }

    // ---- Build the `rflow.reactor` operation ----
    //
    // Because `rflow` is a custom dialect we use OperationBuilder with
    // string-based op names and attributes.
    let mut builder = OperationBuilder::new(name.as_str(), loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "inputs"),
                StringAttribute::new(ctx, &input_names.join(",")).into(),
            ),
            (
                Identifier::new(ctx, "input_types"),
                StringAttribute::new(ctx, &input_types.join(",")).into(),
            ),
            (
                Identifier::new(ctx, "outputs"),
                StringAttribute::new(ctx, &output_names.join(",")).into(),
            ),
            (
                Identifier::new(ctx, "output_types"),
                StringAttribute::new(ctx, &output_types.join(",")).into(),
            ),
        ]);

    // ---- Reactor body region ----
    let region = Region::new();
    let block = Block::new(&[]);

    if let Some(params) = &reactor.params {
        for p in &params.params {
            let op = emit_parameter(ctx, p);
            block.append_operation(op);
        }
    }

    for item in &reactor.body {
        match item {
            ReactorBodyItem::InputPort(_) | ReactorBodyItem::OutputPort(_) => {
            }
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

    region.append_block(block);
    builder = builder.add_regions([region]);
    builder.build().expect("rflow.reactor build failed")
}

fn emit_parameter<'i>(ctx: &'i Context, param: &Parameter<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);
    let ty = type_ref_to_mlir(param.type_ref.as_ref());
    let init = param
        .initializer
        .as_ref()
        .map(|i| initializer_to_str(i))
        .unwrap_or_default();

    OperationBuilder::new("rflow.parameter", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, param.name.value).into(),
            ),
            (
                Identifier::new(ctx, "type"),
                StringAttribute::new(ctx, &ty).into(),
            ),
            (
                Identifier::new(ctx, "value"),
                StringAttribute::new(ctx, &init).into(),
            ),
        ])
        .build()
        .expect("rflow.parameter build failed")
}

fn emit_timer<'i>(ctx: &'i Context, timer: &Timer<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let offset = timer
        .offset
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_else(|| "0".to_string());
    let period = timer
        .period
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_else(|| "0".to_string());

    OperationBuilder::new("rflow.timer", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, timer.name.value).into(),
            ),
            (
                Identifier::new(ctx, "offset"),
                StringAttribute::new(ctx, &offset).into(),
            ),
            (
                Identifier::new(ctx, "period"),
                StringAttribute::new(ctx, &period).into(),
            ),
        ])
        .build()
        .expect("rflow.timer build failed")
}

fn emit_state_var<'i>(ctx: &'i Context, sv: &StateVar<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);
    let ty = type_ref_to_mlir(sv.type_ref.as_ref());
    let init = sv
        .initializer
        .as_ref()
        .map(|i| initializer_to_str(i))
        .unwrap_or_default();

    OperationBuilder::new("rflow.state", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, sv.name.value).into(),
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

fn emit_action<'i>(ctx: &'i Context, action: &Action<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let origin = action
        .origin
        .as_ref()
        .map(|o| o.identifier)
        .unwrap_or("logical");

    let ty = type_ref_to_mlir(action.type_ref.as_ref());
    let min_delay = action
        .min_delay
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_default();
    let min_spacing = action
        .min_spacing
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_default();

    OperationBuilder::new("rflow.action", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, action.name.value).into(),
            ),
            (
                Identifier::new(ctx, "origin"),
                StringAttribute::new(ctx, origin).into(),
            ),
            (
                Identifier::new(ctx, "type"),
                StringAttribute::new(ctx, &ty).into(),
            ),
            (
                Identifier::new(ctx, "min_delay"),
                StringAttribute::new(ctx, &min_delay).into(),
            ),
            (
                Identifier::new(ctx, "min_spacing"),
                StringAttribute::new(ctx, &min_spacing).into(),
            ),
        ])
        .build()
        .expect("rflow.action build failed")
}

fn emit_reaction<'i>(ctx: &'i Context, reaction: &Reaction<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let name = reaction
        .name
        .as_ref()
        .map(|id| id.value)
        .unwrap_or("anonymous");

    let region = Region::new();
    region.append_block(Block::new(&[]));

    OperationBuilder::new("rflow.reaction", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, name).into(),
            ),
        ])
        .add_regions([region])
        .build()
        .expect("rflow.reaction build failed")
}

fn emit_deployment<'i>(ctx: &'i Context, reactor: &Reactor<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let name = reactor
        .name
        .as_ref()
        .map(|id| id.value)
        .unwrap_or("Main");

    let attr_str: Vec<String> = reactor
        .attributes
        .iter()
        .map(|a| {
            let params: Vec<String> = a
                .params
                .iter()
                .map(|p| {
                    let key = p
                        .key
                        .as_ref()
                        .map(|k| format!("{} = ", k.value))
                        .unwrap_or_default();
                    format!("{}{}", key, attr_parm_val_to_str(&p.value))
                })
                .collect();
            if params.is_empty() {
                a.name.value.to_string()
            } else {
                format!("{}({})", a.name.value, params.join(", "))
            }
        })
        .collect();

    let region = Region::new();
    let block = Block::new(&[]);

    for item in &reactor.body {
        match item {
            ReactorBodyItem::Instantiation(inst) => {
                // Inside a deployment reactor, instantiations become `rflow.instance`.
                let op = emit_instance(ctx, inst);
                block.append_operation(op);
            }
            ReactorBodyItem::Connection(c) => {
                let op = emit_connect(ctx, c);
                block.append_operation(op);
            }
            _ => {}
        }
    }

    region.append_block(block);

    OperationBuilder::new("rflow.deployment", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, name).into(),
            ),
            (
                Identifier::new(ctx, "annotations"),
                StringAttribute::new(ctx, &attr_str.join(", ")).into(),
            ),
        ])
        .add_regions([region])
        .build()
        .expect("rflow.deployment build failed")
}

fn emit_instance<'i>(ctx: &'i Context, inst: &Instantiation<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let assigns: Vec<String> = inst
        .assignments
        .iter()
        .map(|a| format!("{} = {}", a.param.value, initializer_to_str(&a.initializer)))
        .collect();

    let attr_str: Vec<String> = inst
        .attributes
        .iter()
        .map(|a| a.name.value.to_string())
        .collect();

    OperationBuilder::new("rflow.instance", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "reactor"),
                StringAttribute::new(ctx, inst.reactor.value).into(),
            ),
            (
                Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, inst.instance.value).into(),
            ),
            (
                Identifier::new(ctx, "params"),
                StringAttribute::new(ctx, &assigns.join(", ")).into(),
            ),
            (
                Identifier::new(ctx, "annotations"),
                StringAttribute::new(ctx, &attr_str.join(", ")).into(),
            ),
        ])
        .build()
        .expect("rflow.instance build failed")
}

fn emit_connect<'i>(ctx: &'i Context, conn: &Connection<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let lhs: Vec<String> = conn.lhs.ports.iter().map(|r| var_ref_to_str(r)).collect();
    let rhs: Vec<String> = conn.rhs.iter().map(|r| var_ref_to_str(r)).collect();

    let after = conn
        .after
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_default();

    let ty = "i32";

    OperationBuilder::new("rflow.connect", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "from"),
                StringAttribute::new(ctx, &lhs.join(", ")).into(),
            ),
            (
                Identifier::new(ctx, "to"),
                StringAttribute::new(ctx, &rhs.join(", ")).into(),
            ),
            (
                Identifier::new(ctx, "after"),
                StringAttribute::new(ctx, &after).into(),
            ),
            (
                Identifier::new(ctx, "type"),
                StringAttribute::new(ctx, ty).into(),
            ),
        ])
        .build()
        .expect("rflow.connect build failed")
}

fn emit_instantiation<'i>(ctx: &'i Context, inst: &Instantiation<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let assigns: Vec<String> = inst
        .assignments
        .iter()
        .map(|a| format!("{} = {}", a.param.value, initializer_to_str(&a.initializer)))
        .collect();

    OperationBuilder::new("rflow.instantiation", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "instance"),
                StringAttribute::new(ctx, inst.instance.value).into(),
            ),
            (
                Identifier::new(ctx, "reactor"),
                StringAttribute::new(ctx, inst.reactor.value).into(),
            ),
            (
                Identifier::new(ctx, "params"),
                StringAttribute::new(ctx, &assigns.join(", ")).into(),
            ),
        ])
        .build()
        .expect("rflow.instantiation build failed")
}

fn emit_connection<'i>(ctx: &'i Context, conn: &Connection<'i>) -> Operation<'i> {
    let loc = Location::unknown(ctx);

    let lhs: Vec<String> = conn.lhs.ports.iter().map(|r| var_ref_to_str(r)).collect();
    let rhs: Vec<String> = conn.rhs.iter().map(|r| var_ref_to_str(r)).collect();
    let after = conn
        .after
        .as_ref()
        .map(|e| expression_to_str(e))
        .unwrap_or_default();

    OperationBuilder::new("rflow.connection", loc)
        .add_attributes(&[
            (
                Identifier::new(ctx, "from"),
                StringAttribute::new(ctx, &lhs.join(", ")).into(),
            ),
            (
                Identifier::new(ctx, "to"),
                StringAttribute::new(ctx, &rhs.join(", ")).into(),
            ),
            (
                Identifier::new(ctx, "after"),
                StringAttribute::new(ctx, &after).into(),
            ),
        ])
        .build()
        .expect("rflow.connection build failed")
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
                format!("{}<{}>", lf_primitive_to_mlir_type(&base_str), args.join(", "))
            }
        }
    }
}

fn lf_primitive_to_mlir_type(name: &str) -> String {
    match name {
        "int" | "int32_t" | "i32" => "i32",
        "uint32_t" | "u32" => "i32",
        "int64_t" | "i64" | "long" => "i64",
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
        BracedList(bl) => {
            let items: Vec<String> = bl.items.iter().map(expression_to_str).collect();
            format!("{{{}}}", items.join(", "))
        }
        BracketList(bl) => {
            let items: Vec<String> = bl.items.iter().map(expression_to_str).collect();
            format!("[{}]", items.join(", "))
        }
        ParenList(pl) => {
            let items: Vec<String> = pl.items.iter().map(expression_to_str).collect();
            format!("({})", items.join(", "))
        }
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
        BracedList(bl) => {
            let items: Vec<String> = bl.items.iter().map(expression_to_str).collect();
            format!("{{{}}}", items.join(", "))
        }
        ParenList(pl) => {
            let items: Vec<String> = pl.items.iter().map(expression_to_str).collect();
            format!("({})", items.join(", "))
        }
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

fn var_ref_or_mode_to_str(v: &crate::ast::VarRefOrModeTransition<'_>) -> String {
    use crate::ast::VarRefOrModeTransition::*;
    match v {
        Transition(t) => format!("{}({})", t.kind.value, t.target.value),
        Var(vr) => var_ref_to_str(vr),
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

