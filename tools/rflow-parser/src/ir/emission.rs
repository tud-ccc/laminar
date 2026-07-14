use crate::{
    ast::{
        Action, ActionOrigin, Assignment, Connection, Deployment, DeploymentBodyItem, Expression,
        Identifier as AstIdent, ImportDecl, Initializer, InputPort, Instantiation, Literal, Model,
        OutputPort, Parameter, Preamble, Reaction, Reactor, ReactorBodyItem, StateVar, TimeVal,
        Timer, TypeRef, VarRef,
    },
    ir::{customattribute::DenseResourceElementsAttribute, utility},
};

use melior::{
    dialect::{arith, llvm, DialectRegistry},
    ir::{
        attribute::{
            ArrayAttribute, Attribute, BoolAttribute, DenseElementsAttribute,
            DenseI32ArrayAttribute, DictionaryAttribute, FlatSymbolRefAttribute, FloatAttribute,
            IntegerAttribute, StringAttribute, TypeAttribute,
        },
        operation::{OperationBuilder, OperationLike, OperationRef, OperationResult},
        r#type::{FunctionType, IntegerType, MemRefType, RankedTensorType},
        Block, BlockLike, BlockRef, Identifier, Location, Module, Operation, Region, RegionLike,
        Type, Value, ValueLike,
    },
    utility::register_all_dialects,
    Context, StringRef,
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
                            &format!(
                                "!rflow.input<{}>",
                                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref())
                            ),
                        )
                        .expect("valid rflow.input type syntax"),
                    );
                    input_locs.push(Location::name(ctx, p.name.value, loc));
                    input_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                }
                ReactorBodyItem::OutputPort(p) => {
                    output_types.push(
                        Type::parse(
                            ctx,
                            &format!(
                                "!rflow.output<{}>",
                                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref())
                            ),
                        )
                        .expect("valid rflow.output type syntax"),
                    );
                    output_locs.push(Location::name(ctx, p.name.value, loc));
                    output_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                }
                _ => {}
            }
        }

        let input_names_attr = ArrayAttribute::new(ctx, &input_name_attrs);
        let output_names_attr = ArrayAttribute::new(ctx, &output_name_attrs);

        // FunctionType::new takes inputs and results as &[Type].
        let function_type = FunctionType::new(ctx, &input_types, &output_types);
        let mut parameter_locs: Vec<Location<'i>> = vec![];
        let mut parameter_name_attrs: Vec<Attribute<'i>> = vec![];
        let mut parameter_typesattr: Vec<Attribute<'i>> = vec![];
        let mut parameter_types: Vec<Type<'i>> = vec![];

        if let Some(params) = &self.params {
            for p in &params.params {
                if let Some(typereference) = &p.type_ref {
                    let type_ref_mlir = Type::parse(
                        ctx,
                        &utility::type_ref_to_mlir(Some(&typereference)).as_str(),
                    )
                    .expect(&format!(
                        "Parameter Type {} unknown for Reactor",
                        p.name.value
                    ));
                    parameter_typesattr.push(TypeAttribute::new(type_ref_mlir.into()).into());
                    parameter_types.push(type_ref_mlir);
                    parameter_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                    parameter_locs.push(Location::name(ctx, p.name.value, loc));
                } else {
                    panic!("Parameter Type missing for Reactor!");
                }
            }
        }
        // Block args = inputs concatenated with outputs, each with its own NamedLocation
        // carrying the port name, in the same order as the names below.
        let block_arg_types: Vec<(Type<'i>, Location<'i>)> = parameter_types
            .iter()
            .copied()
            .zip(parameter_locs.iter().copied())
            .chain(input_types.iter().copied().zip(input_locs.iter().copied()))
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
        let parameter_name_attrs = ArrayAttribute::new(ctx, &parameter_name_attrs);
        let parameter_typesattr = ArrayAttribute::new(ctx, &parameter_typesattr);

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
                ReactorBodyItem::Timer(t) => {
                    let op = t.emit_mlir(ctx, None);
                    block.append_operation(op);
                }
                ReactorBodyItem::Reaction(a) => {
                    let op = a.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                _ => {}
            }
        }

        region.append_block(block);
        rflow::reactor(
            &ctx,
            region,
            StringAttribute::new(ctx, &name),
            function_type_attr,
            input_names_attr,
            output_names_attr,
            parameter_typesattr,
            parameter_name_attrs,
            loc,
        )
        .into()
    }
}

impl<'a> EmitMLIR for StateVar<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(&ctx);
        //let i32_type = IntegerType::new(ctx, 64).into();
        //let op = llvm::poison(i32_type, loc);
        let res_type = Type::parse(
            ctx,
            crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
        )
        .expect("invalid type found for state");
        use crate::ast::{Expression::*, Literal::*};
        let block = block.expect("statevar : block required to be passed for emit_mlir");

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
                            .append_operation(literal_value)
                            .result(0)
                            .unwrap()
                            .into()
                    }
                    ParamRef(p) => {
                        let referenced_operation = search_value_in_block(p.name.value, block);
                        match referenced_operation {
                            Some(op) => op,
                            None => panic!("Reference not found for {}", p.name.value),
                        }
                    }
                    _ => panic!("Time and Code are currently Unhandled for State Variables"),
                };
                rflow::state(
                    &ctx,
                    Type::parse(
                        ctx,
                        crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
                    )
                    .expect("Expected Valid Type for State Variable"),
                    expression_value,
                    Location::name(ctx, self.name.value, Location::unknown(ctx)),
                )
                .into()
            }
            None => {
                let op = llvm::poison(res_type, loc);
                let inserted_op = block.append_operation(op).result(0).unwrap().into();
                rflow::state(
                    &ctx,
                    Type::parse(
                        ctx,
                        crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
                    )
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
    fn emit_mlir<'i>(&self, ctx: &'i Context, _block: Option<&Block<'i>>) -> Operation<'i> {
        use crate::ir::utility::{expr_to_ns, type_ref_to_mlir};

        let loc = Location::name(ctx, self.name.value, Location::unknown(ctx));
        let i64_type = IntegerType::new(ctx, 64).into();

        let mut action = rflow::action(
            ctx,
            Type::parse(ctx, "!rflow.action").expect("valid !rflow.action type"),
            loc,
        );

        let is_physical = self
            .origin
            .as_ref()
            .map(|o| o.identifier == "physical")
            .unwrap_or(false);
        if !is_physical {
            action.set_is_logical(Attribute::unit(ctx));
        }

        if let Some(expr) = self.min_delay.as_ref() {
            action.set_min_delay(IntegerAttribute::new(i64_type, expr_to_ns(expr)));
        }

        if let Some(expr) = self.min_spacing.as_ref() {
            action.set_min_spacing(IntegerAttribute::new(i64_type, expr_to_ns(expr)));
        }

        if let Some(ty) = self.type_ref.as_ref() {
            let mlir_type = Type::parse(ctx, &type_ref_to_mlir(Some(ty)))
                .expect("valid payload type for action");
            action.set_payload_type(TypeAttribute::new(mlir_type.into()));
        }

        action.into()
    }
}

impl EmitMLIR for Timer<'_> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, _block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::name(ctx, self.name.value, Location::unknown(ctx));
        let timer_type = Type::parse(ctx, "!rflow.timer").expect("valid !rflow.timer type");
        let i64_type = IntegerType::new(ctx, 64).into();

        let (offset_val, offset_unit) = crate::ir::utility::expr_to_time(self.offset.as_ref());
        let (period_val, period_unit) = crate::ir::utility::expr_to_time(self.period.as_ref());

        rflow::timer(
            ctx,
            timer_type,
            StringAttribute::new(ctx, self.name.value),
            IntegerAttribute::new(i64_type, offset_val),
            IntegerAttribute::new(i64_type, period_val),
            loc,
        )
        .into()
    }
}

impl<'a> EmitMLIR for Instantiation<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, _block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::name(ctx, self.instance.value, Location::unknown(ctx));

        let entries: Vec<_> = self
            .assignments
            .iter()
            .map(|assignment| {
                (
                    Identifier::new(ctx, assignment.param.value),
                    crate::ir::utility::instantiation_expr_to_attribute(
                        ctx,
                        &assignment.initializer.expr,
                    ),
                )
            })
            .collect();

        //instance.set_parameters(DictionaryAttribute::new(ctx, &entries).into());

        let instance = rflow::instance(
            ctx,
            Type::parse(ctx, "!rflow.instance").expect("Expected Valid Type for Instance"),
            &[],
            FlatSymbolRefAttribute::new(ctx, self.reactor.value),
            StringAttribute::new(ctx, self.instance.value),
            loc,
        );

        instance.into()
    }
}

impl EmitMLIR for Connection<'_> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        todo!()
    }
}

impl EmitMLIR for Deployment<'_> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self.name.as_ref().map(|id| id.value).unwrap_or("");

        let region = Region::new();
        let block = Block::new(&[]);

        for item in &self.body {
            match item {
                DeploymentBodyItem::Instantiation(instantiation) => {
                    let op = instantiation.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                DeploymentBodyItem::Connection(connection) => {
                    let op = connection.emit_mlir(ctx, None);
                    block.append_operation(op);
                }
            }
        }

        region.append_block(block);
        rflow::deployment(&ctx, region, StringAttribute::new(ctx, &name), loc).into()
    }
}

impl<'a> EmitMLIR for Reaction<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::unknown(&ctx);
        let block = block.expect("reaction : block required to be passed for emit_mlir");

        let mut observertypes: Vec<Value<'i, '_>> = vec![];
        let mut observers: Vec<Attribute<'i>> = vec![];
        let mut sourcetypes: Vec<Value<'i, '_>> = vec![];
        let mut sources: Vec<Attribute<'i>> = vec![];
        let mut effecttypes: Vec<Value<'i, '_>> = vec![];
        let mut effects: Vec<Attribute<'i>> = vec![];
        for source in &self.sources {
            match source {
                crate::ast::TriggerRef::Builtin(blt) => {
                    let builtin_op = match blt.trigger.span.as_str() {
                        "startup" => {
                            let op = rflow::startup(
                                &ctx,
                                Type::parse(ctx, "!rflow.trigger")
                                    .expect("valid rflow.input type syntax"),
                                Location::name(
                                    &ctx,
                                    blt.trigger.span.as_str(),
                                    Location::unknown(&ctx),
                                ),
                            );

                            block.append_operation(op.into()).result(0).unwrap().into()
                        }
                        "shutdown" => {
                            let op = rflow::shutdown(
                                &ctx,
                                Type::parse(ctx, "!rflow.trigger")
                                    .expect("valid rflow.input type syntax"),
                                Location::name(
                                    &ctx,
                                    blt.trigger.span.as_str(),
                                    Location::unknown(&ctx),
                                ),
                            );

                            block.append_operation(op.into()).result(0).unwrap().into()
                        }
                        _ => panic!("Unhandled Builtin Type found!"),
                    };
                    sources.push(StringAttribute::new(ctx, blt.trigger.span.as_str()).into());
                    sourcetypes.push(builtin_op);
                }
                crate::ast::TriggerRef::Var(varref) => {
                    let value = match varref {
                        VarRef::Interleaved(ilv) => {
                            todo!("Varref interleaved is not yet implemented!")
                        }
                        VarRef::Dotted(dt) => todo!("VarRef Dotted is not yet implemented!"),
                        VarRef::Simple(s) => {
                            if s.alias.is_some() {
                                todo!("VarRef SimpleType aliases are not yet handled");
                            }

                            sources.push(StringAttribute::new(ctx, s.name.value).into());
                            let referenced_operation = search_value_in_block(s.name.value, block);
                            match referenced_operation {
                                Some(op) => op,
                                None => panic!("Reference not found for {}", s.name.value),
                            }
                        }
                    };
                    sourcetypes.push(value);
                }
            }
        }

        {
            let add_referenced_operations =
                |object: &mut Vec<Attribute<'i>>,
                 objecttype: &mut Vec<Value<'i, '_>>,
                 varrefs: &Vec<VarRef<'a>>,
                 blocki: &Block<'i>| {
                    for varref in varrefs {
                        match varref {
                            VarRef::Interleaved(_) => {
                                todo!("Varref interleaved is not yet implemented!")
                            }
                            VarRef::Dotted(_) => todo!("VarRef Dotted is not yet implemented!"),
                            VarRef::Simple(s) => {
                                if s.alias.is_some() {
                                    todo!("VarRef SimpleType aliases are not yet handled");
                                }

                                object.push(StringAttribute::new(ctx, s.name.value).into());
                                let referenced_value = search_value_in_block(s.name.value, blocki);
                                match referenced_value {
                                    Some(op) => unsafe {
                                        objecttype.push(Value::from_raw(op.to_raw()));
                                    },
                                    None => panic!("Reference not found for {}", s.name.value),
                                }
                            }
                        }
                    }
                };

            if let Some(obs) = self.observers.as_ref() {
                add_referenced_operations(&mut observers, &mut observertypes, &obs.value, &block);
            }
            if let Some(eff) = self.effects.as_ref() {
                add_referenced_operations(&mut effects, &mut effecttypes, &eff.value, &block);
            }
        }
        let location_r: Location<'_> = if let Some(name) = &self.name {
            Location::name(&ctx, name.value, loc)
        } else {
            loc
        };
        let sources = ArrayAttribute::new(ctx, &sources);
        let observers = ArrayAttribute::new(ctx, &observers);
        let effects = ArrayAttribute::new(ctx, &effects);
        let codeblock = if let Some(code) = &self.body {
            code.body.as_str()
        } else {
            ""
        };
        let u8_type = IntegerType::unsigned(ctx, 8);
        /*let codeblock = DenseElementsAttribute::new(
            RankedTensorType::new(&[codeblock.len() as u64], u8_type.into(), None).into(),
            &codeblock
                .as_bytes()
                .iter()
                .map(|value| IntegerAttribute::new(u8_type.into(), *value as i64).into())
                .collect::<Vec<_>>(),
        )
        .unwrap();*/
        let denseresourcename = format!("sourceelement_{}", codeblock.len()); //TODO: Check if a dynamic uniquename be
        let denseresourcename = if let Some(nm) = &self.name {
            nm.value
        } else {
            denseresourcename.as_str()
        };
        let codeblock = DenseResourceElementsAttribute::new(
            RankedTensorType::new(&[codeblock.len() as u64], u8_type.into(), None).into(),
            denseresourcename,
            &codeblock.as_bytes(),
        );

        reaction_custom_builder(
            ctx,
            &sourcetypes,
            &observertypes,
            &effecttypes,
            sources,
            observers,
            effects,
            codeblock,
            location_r,
        )
    }
}

fn search_value_in_block<'a, 'b>(name: &str, block: &'b Block<'a>) -> Option<Value<'a, 'b>> {
    let mut referenced_value: Option<Value<'a, '_>> = None;
    for n in 0..block.argument_count() {
        let arg: Value<'a, '_> = block.argument(n).unwrap().into();
        let location_arg = arg.location();
        if location_arg.is_name()
            && location_arg.name_value().as_string_ref().as_str().unwrap() == name
        {
            referenced_value = Some(arg);
        }
    }
    if referenced_value.is_none() {
        if let Some(op) = search_op_in_block(name, block) {
            referenced_value = Some(op.result(0).unwrap().into());
        }
    }
    referenced_value
}
fn search_op_in_block<'a, 'b>(name: &str, block: &'b Block<'a>) -> Option<OperationRef<'a, 'b>> {
    let mut op = block
        .first_operation()
        .expect("Unexpected error: reference operation not found in block");
    let mut referenced_operation: Option<OperationRef> = None;
    loop {
        let location_op = op.location();
        if location_op.is_name()
            && location_op.name_value().as_string_ref().as_str().unwrap() == name
        {
            referenced_operation = Some(op);
        }
        match op.next_in_block() {
            Some(a) => op = a,
            None => break,
        }
    }
    referenced_operation
}

fn reaction_custom_builder<'c>(
    ctx: &'c Context,
    sourcetypes: &[::melior::ir::Value<'c, '_>],
    observertypes: &[::melior::ir::Value<'c, '_>],
    effecttypes: &[::melior::ir::Value<'c, '_>],
    sources: ::melior::ir::attribute::ArrayAttribute<'c>,
    observers: ::melior::ir::attribute::ArrayAttribute<'c>,
    effects: ::melior::ir::attribute::ArrayAttribute<'c>,
    sourceblock: DenseResourceElementsAttribute<'c>,
    location: ::melior::ir::Location<'c>,
) -> Operation<'c> {
    let mut builder = OperationBuilder::new("rflow.reaction", location);

    builder = builder.add_attributes(&[
        (
            Identifier::new(ctx, "operand_segment_sizes"),
            DenseI32ArrayAttribute::new(
                ctx,
                &[
                    sourcetypes.len() as i32,
                    observertypes.len() as i32,
                    effecttypes.len() as i32,
                ],
            )
            .into(),
        ),
        (
            ::melior::ir::Identifier::new(ctx, "sources"),
            sources.into(),
        ),
        (
            ::melior::ir::Identifier::new(ctx, "observers"),
            observers.into(),
        ),
        (
            ::melior::ir::Identifier::new(ctx, "effects"),
            effects.into(),
        ),
        (
            ::melior::ir::Identifier::new(ctx, "sourceblock"),
            sourceblock.into(),
        ),
    ]);
    builder = builder
        .add_operands(sourcetypes)
        .add_operands(observertypes)
        .add_operands(effecttypes);

    builder.build().expect("valid operation")
}
