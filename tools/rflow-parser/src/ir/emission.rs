use crate::{
    ast::{
        Action, Connection, Deployment, DeploymentBodyItem, Initializer, Instantiation, Integer,
        Model, Preamble, Reaction, Reactor, ReactorBodyItem, StateVar, Timer, VarRef, WidthTerm,
    },
    ir::{custom_attribute::DenseResourceElementsAttribute, utility},
};

use melior::{
    dialect::{arith, llvm},
    ir::{
        attribute::{
            ArrayAttribute, Attribute, BoolAttribute, DenseI32ArrayAttribute,
            FlatSymbolRefAttribute, FloatAttribute, IntegerAttribute, StringAttribute,
            TypeAttribute,
        },
        operation::{OperationBuilder, OperationLike, OperationRef, OperationResult},
        r#type::{FunctionType, IntegerType, RankedTensorType},
        Block, BlockLike, Identifier, Location, Operation, Region, RegionLike, Type, Value,
        ValueLike,
    },
    Context,
};

melior::dialect! {
    name: "rflow",
    files: ["../../include/rflow-mlir/Dialect/RFlow/IR/RFlowOps.td"],
    include_directories: ["../../include/rflow-mlir/Dialect/RFlow/IR/", "../../include/"],
    include_directory_env_vars: ["LLVM_INCLUDE_DIR"],
}

pub trait EmitMLIR {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        panic!("Unimplemented");
    }
    fn emit_mlir_i<'i>(
        &self,
        ctx: &'i Context,
        block: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        panic!("Unimplemented");
    }
    fn emit_mlir_with_model<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        block: Option<&Block<'i>>,
    ) -> Operation<'i> {
        panic!("Unimplemented");
    }
    fn emit_mlir_with_model_and_reactor<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        reactor: &Reactor<'i>,
        block: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        panic!("Unimplemented");
    }
    fn emit_mlir_with_model_and_deployment<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        reactor: &Deployment<'i>,
        block: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        panic!("Unimplemented");
    }
}

impl<'a> EmitMLIR for Reactor<'a> {
    fn emit_mlir_with_model<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: Option<&Block<'i>>,
    ) -> Operation<'i> {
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
                    let width = p
                        .width
                        .as_ref()
                        .and_then(|w| w.terms.first())
                        .and_then(|term| match term {
                            WidthTerm::Integer(ival) => Some(ival.value),
                            _ => None,
                        })
                        .unwrap_or(1);
                    input_types.push(
                        Type::parse(
                            ctx,
                            &format!(
                                "!rflow.input<{}[{}]>",
                                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref()),
                                width
                            ),
                        )
                        .expect("valid rflow.input type syntax"),
                    );
                    input_locs.push(Location::name(ctx, p.name.value, loc));
                    input_name_attrs.push(StringAttribute::new(ctx, p.name.value).into());
                }
                ReactorBodyItem::OutputPort(p) => {
                    let width = p
                        .width
                        .as_ref()
                        .and_then(|w| w.terms.first())
                        .and_then(|term| match term {
                            WidthTerm::Integer(ival) => Some(ival.value),
                            _ => None,
                        })
                        .unwrap_or(1);
                    output_types.push(
                        Type::parse(
                            ctx,
                            &format!(
                                "!rflow.output<{}[{}]>",
                                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref()),
                                width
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

        let mut counter_reaction: u32 = 0;
        let mut counter_connection: u32 = 0;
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
                    let op = t.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                ReactorBodyItem::Reaction(a) => {
                    let op = a.emit_mlir_i(ctx, Some(&block), counter_reaction);
                    block.append_operation(op);
                    counter_reaction += 1;
                }
                ReactorBodyItem::Instantiation(inst) => {
                    let op = inst.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                ReactorBodyItem::Connection(conn) => {
                    let op = conn.emit_mlir_with_model_and_reactor(
                        ctx,
                        model,
                        &self,
                        Some(&block),
                        counter_connection,
                    );
                    block.append_operation(op);
                    counter_connection += 1;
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
        let block = block.expect("statevar : block required to be passed for emit_mlir");

        match &self.initializer {
            Some(s) => {
                let typekind = Type::parse(
                    ctx,
                    crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
                )
                .expect("Expected Valid Type for State Variable");
                let expression_value =
                    add_initializer_as_mlirvalue(ctx, block, s, Some(&typekind), loc);
                rflow::state(
                    &ctx,
                    typekind,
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
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::name(ctx, self.name.value, Location::unknown(ctx));
        let timer_type = Type::parse(ctx, "!rflow.timer").expect("valid !rflow.timer type");
        let block = block.expect("timer: block required to be passed for emit_mlir");
        let i64_type = IntegerType::new(ctx, 64).into();

        let offset_val_ = crate::ir::utility::expr_to_ns(self.offset.as_ref().unwrap());
        let period_val_ = crate::ir::utility::expr_to_ns(self.period.as_ref().unwrap());
        let offset_val = block
            .append_operation(arith::constant(
                ctx,
                IntegerAttribute::new(i64_type, offset_val_).into(),
                Location::unknown(ctx),
            ))
            .result(0)
            .unwrap();
        let period_val = block
            .append_operation(arith::constant(
                ctx,
                IntegerAttribute::new(i64_type, period_val_).into(),
                Location::unknown(ctx),
            ))
            .result(0)
            .unwrap();

        rflow::timer(
            ctx,
            timer_type,
            offset_val.into(),
            period_val.into(),
            IntegerAttribute::new(i64_type, offset_val_).into(),
            IntegerAttribute::new(i64_type, period_val_).into(),
            loc,
        )
        .into()
    }
}

impl<'a> EmitMLIR for Instantiation<'a> {
    fn emit_mlir<'i>(&self, ctx: &'i Context, block: Option<&Block<'i>>) -> Operation<'i> {
        let loc = Location::name(ctx, self.instance.value, Location::unknown(ctx));
        let block = block.expect("instance : block required to be passed for emit_mlir");

        let entries: Vec<_> = self
            .assignments
            .iter()
            .map(|assignment| {
                let location_assignment =
                    Location::name(ctx, assignment.param.value, Location::unknown(ctx));
                add_initializer_as_mlirvalue(
                    ctx,
                    block,
                    &assignment.initializer,
                    None,
                    location_assignment,
                )
            })
            .collect();

        let mut instance = rflow::instance(
            ctx,
            Type::parse(ctx, "!rflow.instance").expect("Expected Valid Type for Instance"),
            &entries,
            FlatSymbolRefAttribute::new(ctx, self.reactor.value),
            loc,
        );

        if let Some(wdth) = &self.width {
            if wdth.terms.len() > 0 {
                if let crate::ast::WidthTerm::Integer(widthinteger) = &wdth.terms[0] {
                    instance.set_width(
                        IntegerAttribute::new(
                            IntegerType::new(ctx, 64).into(),
                            widthinteger.value as i64,
                        )
                        .into(),
                    );
                }
            }
        }
        instance.into()
    }
}

impl<'a> EmitMLIR for Connection<'a> {
    fn emit_mlir_with_model_and_reactor<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        reactor: &Reactor<'i>,
        block: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        self.emit_mlir_with_model_and_reactor_or_deplyment(
            ctx,
            model,
            Some(&reactor),
            None,
            block,
            index,
        )
    }
    fn emit_mlir_with_model_and_deployment<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        deployment: &Deployment<'i>,
        block: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        self.emit_mlir_with_model_and_reactor_or_deplyment(
            ctx,
            model,
            None,
            Some(&deployment),
            block,
            index,
        )
    }
}

impl<'a> Connection<'a> {
    fn emit_mlir_with_model_and_reactor_or_deplyment<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        reactor: Option<&Reactor<'i>>,
        deployment: Option<&Deployment<'i>>,
        block: Option<&Block<'i>>,
        index_id: u32,
    ) -> Operation<'i> {
        let block = block.expect("connection : block required to be passed for emit_mlir");
        if self.lhs.ports.len() > 1 || self.rhs.len() > 1 {
            todo!("Multi input and output ports for connection needs to be handled");
        }
        let extract_port = |var_ref: &VarRef<'a>| -> (&str, &str) {
            let VarRef::Dotted(inst_dot_port) = var_ref else {
                panic!("Ports details missing");
            };
            if inst_dot_port.alias.is_some() {
                panic!("VarRef SimpleType aliases not supported for Connections");
            }
            (inst_dot_port.container.value, inst_dot_port.variable.value)
        };

        let src_port = extract_port(&self.lhs.ports[0]);
        let dest_port = extract_port(&self.rhs[0]);
        let mut src_reactor: Option<(&'i str, u64)> = None;
        let mut dest_reactor: Option<(&'i str, u64)> = None;
        let update_reactor_details_fn =
            |i: &Instantiation<'i>,
             src_reactor: &mut Option<(&'i str, u64)>,
             dest_reactor: &mut Option<(&'i str, u64)>| {
                let bank_width: u64 = i
                    .width
                    .as_ref()
                    .and_then(|w| w.terms.first())
                    .and_then(|term| match term {
                        WidthTerm::Integer(ival) => Some(ival.value),
                        _ => None,
                    })
                    .unwrap_or(0);
                if i.instance.value == src_port.0 {
                    *src_reactor = Some((i.reactor.value, bank_width));
                } else if i.instance.value == dest_port.0 {
                    *dest_reactor = Some((i.reactor.value, bank_width));
                }
            };
        if let Some(r) = reactor {
            for item in &r.body {
                if src_reactor.is_some() && dest_reactor.is_some() {
                    break;
                }
                if let ReactorBodyItem::Instantiation(i) = item {
                    update_reactor_details_fn(&i, &mut src_reactor, &mut dest_reactor);
                }
            }
        }
        if let Some(d) = deployment {
            for item in &d.body {
                if src_reactor.is_some() && dest_reactor.is_some() {
                    break;
                }
                if let DeploymentBodyItem::Instantiation(i) = item {
                    update_reactor_details_fn(&i, &mut src_reactor, &mut dest_reactor);
                }
            }
        }

        let src_reactor = src_reactor.expect("Connection Source Reactor not found");
        let dest_reactor = dest_reactor.expect("Connection Destination Reactor not found");
        let mut src_port_index: Option<(usize, u64)> = None;
        let mut dst_port_index: Option<(usize, u64)> = None;

        for reactor_i in &model.reactors {
            if src_port_index.is_some() && dst_port_index.is_some() {
                break;
            }
            let Some(nm) = &reactor_i.name else { continue };

            if nm.value == src_reactor.0 {
                src_port_index = reactor_i
                    .body
                    .iter()
                    .filter_map(|b| match b {
                        ReactorBodyItem::OutputPort(op) => Some(op),
                        _ => None,
                    })
                    .enumerate()
                    .find(|(_, op)| op.name.value == src_port.1)
                    .map(|(pos, op)| {
                        let mut portindex: u64 = 0;
                        if let Some(width) = &op.width {
                            if width.terms.len() > 0 {
                                if let WidthTerm::Integer(i) = &width.terms[0] {
                                    portindex = i.value
                                }
                            }
                        }
                        (pos, portindex)
                    });
            } else if nm.value == dest_reactor.0 {
                dst_port_index = reactor_i
                    .body
                    .iter()
                    .filter_map(|b| match b {
                        ReactorBodyItem::InputPort(ip) => Some(ip),
                        _ => None,
                    })
                    .enumerate()
                    .find(|(_, op)| op.name.value == dest_port.1)
                    .map(|(pos, op)| {
                        let mut portindex: u64 = 0;
                        if let Some(width) = &op.width {
                            if width.terms.len() > 0 {
                                if let WidthTerm::Integer(i) = &width.terms[0] {
                                    portindex = i.value
                                }
                            }
                        }
                        (pos, portindex)
                    });
            }
        }

        let src_port_index = src_port_index.expect("src output port not found");
        let dst_port_index = dst_port_index.expect("dst input port not found");

        //TODO: For now we only handle single ports index
        let mut connect_op_ = rflow::connect(
            ctx,
            search_value_in_block(src_port.0, block)
                .expect(format!("Instance {} not found", src_port.1).as_str()),
            search_value_in_block(dest_port.0, block)
                .expect(format!("Instance {} not found", dest_port.1).as_str()),
            IntegerAttribute::new(IntegerType::new(ctx, 64).into(), src_port_index.0 as i64).into(),
            IntegerAttribute::new(IntegerType::new(ctx, 64).into(), dst_port_index.0 as i64).into(),
            Location::unknown(ctx),
        );

        if src_reactor.1 != 0 && src_port_index.1 == 0 {
            let mut src_bank_curr_i: u64 = 0;
            for i in 0..(src_reactor.1 - 1) {
                if dest_reactor.1 == 0 && i < (dst_port_index.1 - 1) {
                    let mut connect_op_c = connect_op_.clone();
                    connect_op_c.set_source_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_source_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_dest_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_dest_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_unique_id(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        index_id as i64,
                    ));
                    block.append_operation(connect_op_c.into());
                } else if dst_port_index.1 == 0 && i < (dest_reactor.1 - 1) {
                    let mut connect_op_c = connect_op_.clone();
                    connect_op_c.set_source_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_source_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_dest_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_dest_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_unique_id(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        index_id as i64,
                    ));
                    block.append_operation(connect_op_c.into());
                } else {
                    todo!("Case of Multiports and multibanks need to be handled");
                }
                src_bank_curr_i = i + 1;
            }
            if dest_reactor.1 == 0 && src_bank_curr_i < dst_port_index.1 {
                connect_op_.set_source_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_bank_curr_i as i64,
                ));
                connect_op_.set_source_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_dest_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_dest_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_bank_curr_i as i64,
                ));
            } else if dst_port_index.1 == 0 && src_bank_curr_i < dest_reactor.1 {
                connect_op_.set_source_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_bank_curr_i as i64,
                ));
                connect_op_.set_source_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_dest_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_bank_curr_i as i64,
                ));
                connect_op_.set_dest_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
            }
        } else if src_reactor.1 == 0 && src_port_index.1 != 0 {
            let mut src_port_curr_i: u64 = 0;
            for i in 0..(src_port_index.1 - 1) {
                if dest_reactor.1 == 0 && i < (dst_port_index.1 - 1) {
                    let mut connect_op_c = connect_op_.clone();
                    connect_op_c.set_source_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_source_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_dest_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_dest_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_unique_id(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        index_id as i64,
                    ));
                    block.append_operation(connect_op_c.into());
                } else if dst_port_index.1 == 0 && i < (dest_reactor.1 - 1) {
                    let mut connect_op_c = connect_op_.clone();
                    connect_op_c.set_source_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_source_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_dest_bank_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        i as i64,
                    ));
                    connect_op_c.set_dest_port_index(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        0 as i64,
                    ));
                    connect_op_c.set_unique_id(IntegerAttribute::new(
                        IntegerType::new(ctx, 64).into(),
                        index_id as i64,
                    ));
                    block.append_operation(connect_op_c.into());
                } else {
                    todo!("Case of Multiports and multibanks need to be handled");
                }
                src_port_curr_i = i + 1;
            }
            if dest_reactor.1 == 0 && src_port_curr_i < dst_port_index.1 {
                connect_op_.set_source_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_source_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_port_curr_i as i64,
                ));
                connect_op_.set_dest_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_dest_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_port_curr_i as i64,
                ));
            } else if dst_port_index.1 == 0 && src_port_curr_i < dest_reactor.1 {
                connect_op_.set_source_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
                connect_op_.set_source_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_port_curr_i as i64,
                ));
                connect_op_.set_dest_bank_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    src_port_curr_i as i64,
                ));
                connect_op_.set_dest_port_index(IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    0 as i64,
                ));
            }
        }
        connect_op_.set_unique_id(IntegerAttribute::new(
            IntegerType::new(ctx, 64).into(),
            index_id as i64,
        ));
        connect_op_.into()
    }
}
impl EmitMLIR for Deployment<'_> {
    fn emit_mlir_with_model<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: Option<&Block<'i>>,
    ) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self.name.as_ref().map(|id| id.value).unwrap_or("");

        let region = Region::new();
        let block = Block::new(&[]);

        let mut counter_connection: u32 = 0;
        for item in &self.body {
            match item {
                DeploymentBodyItem::Instantiation(instantiation) => {
                    let op = instantiation.emit_mlir(ctx, Some(&block));
                    block.append_operation(op);
                }
                DeploymentBodyItem::Connection(conn) => {
                    let op = conn.emit_mlir_with_model_and_deployment(
                        ctx,
                        model,
                        &self,
                        Some(&block),
                        counter_connection,
                    );
                    block.append_operation(op);
                    counter_connection += 1;
                }
            }
        }

        region.append_block(block);
        rflow::deployment(&ctx, region, StringAttribute::new(ctx, &name), loc).into()
    }
}

impl<'a> EmitMLIR for Reaction<'a> {
    fn emit_mlir_i<'i>(
        &self,
        ctx: &'i Context,
        block: Option<&Block<'i>>,
        index_r: u32,
    ) -> Operation<'i> {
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
                                Type::parse(ctx, "!rflow.startup")
                                    .expect("valid rflow.startup type syntax"),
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
                                Type::parse(ctx, "!rflow.shutdown")
                                    .expect("valid rflow.shutdown type syntax"),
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
            code.body.as_str().trim()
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
        let denseresourcename = format!("sourceelement_{}", &codeblock.len()); //TODO: Check if a dynamic uniquename be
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
            self.name
                .as_ref()
                .map(|id| id.value)
                .unwrap_or(&format!("reaction{}", index_r)),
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

impl<'a> EmitMLIR for Preamble<'a> {
    fn emit_mlir_i<'i>(
        &self,
        ctx: &'i Context,
        _: Option<&Block<'i>>,
        index: u32,
    ) -> Operation<'i> {
        let loc = Location::unknown(&ctx);

        let codeblock = self.code.body.as_str().trim();

        let u8_type = IntegerType::unsigned(ctx, 8);
        let denseresourcename = format!("sourceelement_{}", &codeblock.len()); //TODO: Check if a dynamic uniquename be
        let codeblock = DenseResourceElementsAttribute::new(
            RankedTensorType::new(&[codeblock.len() as u64], u8_type.into(), None).into(),
            denseresourcename.as_str(),
            &codeblock.as_bytes(),
        );

        let mut builder = OperationBuilder::new("rflow.preamble", loc);

        builder = builder.add_attributes(&[
            (
                ::melior::ir::Identifier::new(ctx, "sourceblock"),
                codeblock.into(),
            ),
            (
                ::melior::ir::Identifier::new(ctx, "sym_name"),
                StringAttribute::new(ctx, &format!("preamble{}", index)).into(),
            ),
        ]);

        builder.build().expect("valid operation")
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

fn add_initializer_as_mlirvalue<'a, 'b>(
    ctx: &'a Context,
    block: &'b Block<'a>,
    initializer: &'b Initializer<'b>,
    typekind: Option<&'b Type<'a>>,
    location: Location<'a>,
) -> Value<'a, 'b>
where
    'a: 'b,
{
    use crate::ast::{Expression::*, Literal::*};
    let expression_value = match &initializer.expr {
        Literal(le) => {
            let literal_value = match &le.literal {
                Int(i) => {
                    let typekind_ = if let Some(tk) = typekind {
                        *tk
                    } else {
                        IntegerType::new(ctx, 64).into()
                    };
                    arith::constant(
                        ctx,
                        IntegerAttribute::new(typekind_, i.value).into(),
                        location,
                    )
                }
                Float(f) => arith::constant(
                    ctx,
                    FloatAttribute::new(ctx, Type::float64(ctx), f.value).into(),
                    location,
                ),
                Bool(b) => arith::constant(ctx, BoolAttribute::new(ctx, b.value).into(), location),
                Str(s) => arith::constant(
                    ctx,
                    StringAttribute::new(ctx, s.span.as_str()).into(),
                    location,
                ),
                Char(c) => arith::constant(
                    ctx,
                    StringAttribute::new(ctx, c.span.as_str()).into(),
                    location,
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
        _ => panic!("Time and Code are currently Unhandled for Variables"),
    };
    expression_value
}

//We need a custom reaction builder function only because operand_segment_sizes is not handled by
//the melior based builder
fn reaction_custom_builder<'c>(
    ctx: &'c Context,
    name: &str,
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
        (
            ::melior::ir::Identifier::new(ctx, "sym_name"),
            StringAttribute::new(ctx, name).into(),
        ),
    ]);
    builder = builder
        .add_operands(sourcetypes)
        .add_operands(observertypes)
        .add_operands(effecttypes);

    builder.build().expect("valid operation")
}
