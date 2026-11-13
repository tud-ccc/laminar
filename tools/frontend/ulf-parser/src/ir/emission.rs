mod connection;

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
        operation::{OperationBuilder, OperationLike, OperationResult},
        r#type::{FunctionType, IntegerType, RankedTensorType},
        Block, BlockLike, Identifier, Location, Operation, Region, RegionLike, Type, Value,
        ValueLike,
    },
    Context,
};

melior::dialect! {
    name: "rflow",
    files: ["rflow-mlir/Dialect/RFlow/IR/RFlowOps.td"],
    include_directory_env_vars: ["RFLOW_INCLUDE_DIR", "LLVM_INCLUDE_DIR"],
}

/// Operations placed into the block of an enclosing reactor or module.
pub trait EmitMLIRComponent {
    fn emit_component<'i>(&self, ctx: &'i Context, block: &Block<'i>) -> Operation<'i>;
}

/// Reactors, deployments and instances, which need the model to resolve
/// reactor definitions.
pub trait EmitMLIRStructure {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        block: &Block<'i>,
    ) -> Operation<'i>;
}

/// Connections resolve instances of the enclosing body. unique_id identifies
/// the source connection group in codegen. A multiport connection emits one
/// operation per channel.
pub trait EmitMLIRConnection {
    fn emit_connection<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        instances: &[&Instantiation<'_>],
        block: &Block<'i>,
        unique_id: u32,
    ) -> Vec<Operation<'i>>;
}

/// Connections copied by elaboration keep the location of their source
/// connection, which gives them one shared group ID.
#[derive(Default)]
struct ConnectionGroups {
    last: Option<(usize, usize)>,
    count: u32,
}

impl ConnectionGroups {
    fn id(&mut self, connection: &Connection<'_>) -> u32 {
        let origin = match connection.lhs.ports.first() {
            Some(VarRef::Simple(s)) => &s.name.span,
            Some(VarRef::Dotted(d)) => &d.container.span,
            Some(VarRef::Interleaved(i)) => &i.variable.span,
            None => unreachable!("validated connection has a source"),
        };
        let origin = (origin.start(), origin.end());
        if self.last != Some(origin) {
            self.last = Some(origin);
            self.count += 1;
        }
        self.count - 1
    }
}

/// A reaction or preamble with the symbol name chosen by its parent.
pub struct Named<'a, T> {
    pub node: &'a T,
    pub sym_name: &'a str,
}

impl EmitMLIRStructure for Reactor<'_> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: &Block<'i>,
    ) -> Operation<'i> {
        let reactor = self;
        let loc = Location::unknown(ctx);
        let name = reactor.name.as_ref().map(|id| &*id.value).unwrap_or("");

        let mut input_types: Vec<Type<'i>> = vec![];
        let mut output_types: Vec<Type<'i>> = vec![];
        let mut input_locs: Vec<Location<'i>> = vec![];
        let mut output_locs: Vec<Location<'i>> = vec![];
        let mut input_name_attrs: Vec<Attribute<'i>> = vec![];
        let mut output_name_attrs: Vec<Attribute<'i>> = vec![];

        for item in &reactor.body {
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
                    input_locs.push(Location::name(ctx, &*p.name.value, loc));
                    input_name_attrs.push(StringAttribute::new(ctx, &*p.name.value).into());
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
                    output_locs.push(Location::name(ctx, &*p.name.value, loc));
                    output_name_attrs.push(StringAttribute::new(ctx, &*p.name.value).into());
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

        if let Some(params) = &reactor.params {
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
                    parameter_name_attrs.push(StringAttribute::new(ctx, &*p.name.value).into());
                    parameter_locs.push(Location::name(ctx, &*p.name.value, loc));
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

        // Reserve later explicit declarations too. Generated names remain
        // distinct because the counter only advances within this reactor.
        let explicit_reaction_names: std::collections::BTreeSet<_> = reactor
            .body
            .iter()
            .filter_map(|item| match item {
                ReactorBodyItem::Reaction(reaction) => {
                    reaction.name.as_ref().map(|name| &*name.value)
                }
                _ => None,
            })
            .collect();
        let mut counter_reaction: u32 = 0;
        let instances: Vec<_> = reactor
            .body
            .iter()
            .filter_map(|item| match item {
                ReactorBodyItem::Instantiation(i) => Some(i),
                _ => None,
            })
            .collect();
        let mut groups = ConnectionGroups::default();
        for item in &reactor.body {
            match item {
                ReactorBodyItem::Instantiation(instance) => {
                    block.append_operation(instance.emit_structure(ctx, model, &block));
                }
                ReactorBodyItem::Connection(connection) => {
                    let id = groups.id(connection);
                    for op in connection.emit_connection(ctx, model, &instances, &block, id) {
                        block.append_operation(op);
                    }
                }
                ReactorBodyItem::StateVar(s) => {
                    let op = s.emit_component(ctx, &block);
                    block.append_operation(op);
                }
                ReactorBodyItem::Action(a) => {
                    let op = a.emit_component(ctx, &block);
                    block.append_operation(op);
                }
                ReactorBodyItem::Timer(t) => {
                    let op = t.emit_component(ctx, &block);
                    block.append_operation(op);
                }
                ReactorBodyItem::Reaction(a) => {
                    let sym_name = match &a.name {
                        Some(name) => name.value.to_string(),
                        None => {
                            while explicit_reaction_names
                                .contains(format!("reaction{}", counter_reaction).as_str())
                            {
                                counter_reaction += 1;
                            }
                            format!("reaction{}", counter_reaction)
                        }
                    };
                    let op = Named {
                        node: a,
                        sym_name: &sym_name,
                    }
                    .emit_with_context(ctx, model, &instances, &block);
                    block.append_operation(op);
                    counter_reaction += 1;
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

impl<'a> EmitMLIRComponent for StateVar<'a> {
    fn emit_component<'i>(&self, ctx: &'i Context, block: &Block<'i>) -> Operation<'i> {
        let loc = Location::unknown(&ctx);
        //let i32_type = IntegerType::new(ctx, 64).into();
        //let op = llvm::poison(i32_type, loc);
        let res_type = Type::parse(
            ctx,
            crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
        )
        .expect("invalid type found for state");

        match &self.initializer {
            Some(s) => {
                let typekind = Type::parse(
                    ctx,
                    crate::ir::utility::type_ref_to_mlir(self.type_ref.as_ref()).as_str(),
                )
                .expect("Expected Valid Type for State Variable");
                let expression_value =
                    add_initializer_as_mlirvalue(ctx, block, s, Some(typekind), loc);
                rflow::state(
                    &ctx,
                    typekind,
                    expression_value,
                    Location::name(ctx, &*self.name.value, Location::unknown(ctx)),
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
                    Location::name(ctx, &*self.name.value, Location::unknown(ctx)),
                )
                .into()
            }
        }
    }
}

impl<'a> EmitMLIRComponent for Action<'a> {
    fn emit_component<'i>(&self, ctx: &'i Context, _block: &Block<'i>) -> Operation<'i> {
        use crate::ir::utility::{expr_to_ns, type_ref_to_mlir};

        let loc = Location::name(ctx, &*self.name.value, Location::unknown(ctx));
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

        if let Some(annotation) = self
            .annotations
            .iter()
            .find(|annotation| annotation.name.value == "max_pending_events")
        {
            if let Some(crate::ast::AttrParmValue::Literal(crate::ast::Literal::Int(value))) =
                annotation.params.first().map(|parameter| &parameter.value)
            {
                action.set_max_pending_events(IntegerAttribute::new(i64_type, value.value));
            }
        }

        if let Some(ty) = self.type_ref.as_ref() {
            let mlir_type = Type::parse(ctx, &type_ref_to_mlir(Some(ty)))
                .expect("valid payload type for action");
            action.set_payload_type(TypeAttribute::new(mlir_type.into()));
        }

        action.into()
    }
}

impl EmitMLIRComponent for Timer<'_> {
    fn emit_component<'i>(&self, ctx: &'i Context, block: &Block<'i>) -> Operation<'i> {
        let loc = Location::name(ctx, &*self.name.value, Location::unknown(ctx));
        let timer_type = Type::parse(ctx, "!rflow.timer").expect("valid !rflow.timer type");
        let i64_type = IntegerType::new(ctx, 64).into();

        // As in LF, a missing offset or period is zero. A `time` parameter is
        // the reactor's block argument of that name.
        let operand = |e: Option<&crate::ast::Expression<'_>>| -> Value<'i, '_> {
            if let Some(crate::ast::Expression::ParamRef(p)) = e {
                return search_value_in_block(&p.name.value, block)
                    .expect("validated time parameter");
            }
            let ns = e.map_or(0, crate::ir::utility::expr_to_ns);
            block
                .append_operation(arith::constant(
                    ctx,
                    IntegerAttribute::new(i64_type, ns).into(),
                    Location::unknown(ctx),
                ))
                .result(0)
                .unwrap()
                .into()
        };
        let offset_val = operand(self.offset.as_ref());
        let period_val = operand(self.period.as_ref());

        rflow::timer(ctx, timer_type, offset_val, period_val, loc).into()
    }
}

impl EmitMLIRStructure for Instantiation<'_> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        block: &Block<'i>,
    ) -> Operation<'i> {
        let source = self;
        let loc = Location::name(ctx, &self.instance.value, Location::unknown(ctx));
        let reactor = model
            .reactors
            .iter()
            .find(|reactor| {
                reactor
                    .name
                    .as_ref()
                    .is_some_and(|name| name.value == source.reactor.value)
            })
            .unwrap_or_else(|| panic!("reactor '{}' not found", source.reactor.value));
        let parameters = reactor
            .params
            .as_ref()
            .map(|parameters| parameters.params.as_slice())
            .unwrap_or_default();

        for assignment in &source.assignments {
            if !parameters
                .iter()
                .any(|parameter| parameter.name.value == assignment.param.value)
            {
                panic!(
                    "parameter '{}' not found in reactor '{}'",
                    assignment.param.value, source.reactor.value
                );
            }
        }

        let entries: Vec<_> = parameters
            .iter()
            .map(|parameter| {
                let initializer = source
                    .assignments
                    .iter()
                    .find(|assignment| assignment.param.value == parameter.name.value)
                    .map(|assignment| &assignment.initializer)
                    .or(parameter.initializer.as_ref())
                    .unwrap_or_else(|| {
                        panic!(
                            "parameter '{}' in reactor '{}' requires a value",
                            parameter.name.value, source.reactor.value
                        )
                    });
                let parameter_loc =
                    Location::name(ctx, &*parameter.name.value, Location::unknown(ctx));
                let parameter_type = Type::parse(
                    ctx,
                    utility::type_ref_to_mlir(parameter.type_ref.as_ref()).as_str(),
                )
                .unwrap_or_else(|| {
                    panic!(
                        "invalid type for parameter '{}' in reactor '{}'",
                        parameter.name.value, source.reactor.value
                    )
                });
                add_initializer_as_mlirvalue(
                    ctx,
                    block,
                    initializer,
                    Some(parameter_type),
                    parameter_loc,
                )
            })
            .collect();

        let instance = rflow::instance(
            ctx,
            Type::parse(ctx, "!rflow.instance").expect("Expected Valid Type for Instance"),
            &entries,
            FlatSymbolRefAttribute::new(ctx, &*source.reactor.value),
            loc,
        );

        instance.into()
    }
}

impl EmitMLIRStructure for Deployment<'_> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: &Block<'i>,
    ) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self
            .name
            .as_ref()
            .map(|id| &*id.value)
            .unwrap_or("deployment");

        let region = Region::new();
        let block = Block::new(&[]);

        let instances: Vec<_> = self
            .body
            .iter()
            .filter_map(|item| match item {
                DeploymentBodyItem::Instantiation(i) => Some(i),
                DeploymentBodyItem::Connection(_) => None,
            })
            .collect();
        let mut groups = ConnectionGroups::default();
        for item in &self.body {
            match item {
                DeploymentBodyItem::Instantiation(instance) => {
                    block.append_operation(instance.emit_structure(ctx, model, &block));
                }
                DeploymentBodyItem::Connection(connection) => {
                    let id = groups.id(connection);
                    for op in connection.emit_connection(ctx, model, &instances, &block, id) {
                        block.append_operation(op);
                    }
                }
            }
        }

        region.append_block(block);
        rflow::deployment(&ctx, region, StringAttribute::new(ctx, &name), loc).into()
    }
}

impl<'a> Named<'_, Reaction<'a>> {
    fn emit_with_context<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        instances: &[&Instantiation<'_>],
        block: &Block<'i>,
    ) -> Operation<'i> {
        let Named {
            node: reaction,
            sym_name,
        } = *self;
        let loc = Location::unknown(ctx);

        let mut observertypes: Vec<Value<'i, '_>> = vec![];
        let mut observers: Vec<Attribute<'i>> = vec![];
        let mut sourcetypes: Vec<Value<'i, '_>> = vec![];
        let mut sources: Vec<Attribute<'i>> = vec![];
        let mut effecttypes: Vec<Value<'i, '_>> = vec![];
        let mut effects: Vec<Attribute<'i>> = vec![];
        for source in &reaction.sources {
            match source {
                crate::ast::TriggerRef::Builtin(blt) => {
                    let builtin_val = match blt.trigger.span.as_str() {
                        "startup" => {
                            let op = rflow::startup(
                                ctx,
                                Type::parse(ctx, "!rflow.startup")
                                    .expect("valid rflow.startup type"),
                                Location::name(
                                    ctx,
                                    blt.trigger.span.as_str(),
                                    Location::unknown(ctx),
                                ),
                            );
                            block.append_operation(op.into()).result(0).unwrap().into()
                        }
                        "shutdown" => {
                            let op = rflow::shutdown(
                                ctx,
                                Type::parse(ctx, "!rflow.shutdown")
                                    .expect("valid rflow.shutdown type"),
                                Location::name(
                                    ctx,
                                    blt.trigger.span.as_str(),
                                    Location::unknown(ctx),
                                ),
                            );
                            block.append_operation(op.into()).result(0).unwrap().into()
                        }
                        _ => panic!("unhandled builtin trigger"),
                    };
                    sources.push(StringAttribute::new(ctx, blt.trigger.span.as_str()).into());
                    sourcetypes.push(builtin_val);
                }
                crate::ast::TriggerRef::Var(varref) => {
                    let (name, val) =
                        resolve_varref_to_value(varref, ctx, block, model, instances, false);
                    sources.push(StringAttribute::new(ctx, &name).into());
                    sourcetypes.push(val);
                }
            }
        }

        if let Some(obs) = reaction.observers.as_ref() {
            for varref in &obs.value {
                let (name, val) =
                    resolve_varref_to_value(varref, ctx, block, model, instances, false);
                observers.push(StringAttribute::new(ctx, &name).into());
                observertypes.push(val);
            }
        }
        if let Some(eff) = reaction.effects.as_ref() {
            for varref in &eff.value {
                let (name, val) =
                    resolve_varref_to_value(varref, ctx, block, model, instances, true);
                effects.push(StringAttribute::new(ctx, &name).into());
                effecttypes.push(val);
            }
        }
        let location_r: Location<'_> = if let Some(name) = &reaction.name {
            Location::name(&ctx, &*name.value, loc)
        } else {
            loc
        };
        let sources = ArrayAttribute::new(ctx, &sources);
        let observers = ArrayAttribute::new(ctx, &observers);
        let effects = ArrayAttribute::new(ctx, &effects);
        let codeblock = if let Some(code) = &reaction.body {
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
        let denseresourcename = if let Some(nm) = &reaction.name {
            &*nm.value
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
            sym_name,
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

impl EmitMLIRComponent for Named<'_, Preamble<'_>> {
    fn emit_component<'i>(&self, ctx: &'i Context, _: &Block<'i>) -> Operation<'i> {
        let loc = Location::unknown(&ctx);

        let codeblock = self.node.code.body.as_str().trim();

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
                StringAttribute::new(ctx, self.sym_name).into(),
            ),
        ]);

        builder.build().expect("valid operation")
    }
}
/// Finds the port index and MLIR payload type string for a named port on a
/// nested reactor instance. `is_output` selects output vs input ports.
fn find_port_on_nested_instance(
    instance_name: &str,
    port_name: &str,
    is_output: bool,
    instances: &[&Instantiation<'_>],
    model: &crate::ast::Model<'_>,
) -> (usize, String) {
    let instance = instances
        .iter()
        .find(|i| i.instance.value == instance_name)
        .unwrap_or_else(|| panic!("instance '{}' not found", instance_name));
    model
        .instance_ports(instance, is_output)
        .iter()
        .enumerate()
        .find(|(_, p)| p.name.value == port_name)
        .map(|(index, p)| {
            // Match the reactor's port type, which carries the multiport width.
            let payload = crate::ir::utility::type_ref_to_mlir(p.type_ref);
            match p.width.map(|w| w.terms.as_slice()) {
                Some([WidthTerm::Integer(n)]) => (index, format!("{payload}[{}]", n.value)),
                _ => (index, payload),
            }
        })
        .unwrap_or_else(|| {
            panic!(
                "port '{}' not found on instance '{}'",
                port_name, instance_name
            )
        })
}

/// Emits a `rflow.get_port` op into `block` and returns the resulting SSA value.
fn emit_get_port_op<'i, 'b>(
    ctx: &'i Context,
    block: &'b Block<'i>,
    instance_name: &str,
    port_name: &str,
    port_index: usize,
    is_output: bool,
    result_type: Type<'i>,
) -> Value<'i, 'b> {
    let instance_val = search_value_in_block(instance_name, block)
        .unwrap_or_else(|| panic!("instance '{}' not found in block", instance_name));
    let loc = Location::name(
        ctx,
        &format!("{}.{}", instance_name, port_name),
        Location::unknown(ctx),
    );
    let i64_type = IntegerType::new(ctx, 64).into();
    let mut attrs: Vec<(Identifier<'_>, Attribute<'_>)> = vec![
        (
            Identifier::new(ctx, "port"),
            IntegerAttribute::new(i64_type, port_index as i64).into(),
        ),
        (
            Identifier::new(ctx, "port_name"),
            StringAttribute::new(ctx, port_name).into(),
        ),
    ];
    if is_output {
        attrs.push((Identifier::new(ctx, "isoutput"), Attribute::unit(ctx)));
    }
    let op = OperationBuilder::new("rflow.get_port", loc)
        .add_operands(&[instance_val])
        .add_results(&[result_type])
        .add_attributes(&attrs)
        .build()
        .expect("valid rflow.get_port");
    block.append_operation(op).result(0).unwrap().into()
}

/// Resolves a `VarRef` inside a reaction to its MLIR name string and SSA value.
/// For `Simple` refs this searches block arguments and prior ops.
/// For `Dotted` refs this emits a `rflow.get_port` op.
/// `is_effect` distinguishes effects (child inputs) from sources/observers
/// (child outputs).
fn resolve_varref_to_value<'i, 'b>(
    varref: &VarRef<'_>,
    ctx: &'i Context,
    block: &'b Block<'i>,
    model: &crate::ast::Model<'_>,
    instances: &[&Instantiation<'_>],
    is_effect: bool,
) -> (String, Value<'i, 'b>) {
    match varref {
        VarRef::Simple(s) => {
            let val = search_value_in_block(&*s.name.value, block)
                .unwrap_or_else(|| panic!("reference not found for '{}'", s.name.value));
            (s.name.value.to_string(), val)
        }
        VarRef::Dotted(dt) => {
            let is_output = !is_effect;
            let (port_index, payload_type) = find_port_on_nested_instance(
                &*dt.container.value,
                &*dt.variable.value,
                is_output,
                instances,
                model,
            );
            let type_str = if is_output {
                format!("!rflow.output<{}>", payload_type)
            } else {
                format!("!rflow.input<{}>", payload_type)
            };
            let result_type = Type::parse(ctx, &type_str).expect("valid nested port type");
            let val = emit_get_port_op(
                ctx,
                block,
                &*dt.container.value,
                &*dt.variable.value,
                port_index,
                is_output,
                result_type,
            );
            (format!("{}.{}", dt.container.value, dt.variable.value), val)
        }
        VarRef::Interleaved(_) => panic!("interleaved VarRef not yet supported in reactions"),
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
    if referenced_value.is_some() {
        return referenced_value;
    }
    let mut op = block.first_operation()?;
    loop {
        let location_op = op.location();
        if location_op.is_name()
            && location_op.name_value().as_string_ref().as_str().unwrap() == name
        {
            // A named reaction has no SSA result and must not shadow a value.
            if let Ok(result) = op.result(0) {
                referenced_value = Some(result.into());
            }
        }
        match op.next_in_block() {
            Some(a) => op = a,
            None => break,
        }
    }
    referenced_value
}

fn add_initializer_as_mlirvalue<'a, 'b>(
    ctx: &'a Context,
    block: &'b Block<'a>,
    initializer: &'b Initializer<'b>,
    typekind: Option<Type<'a>>,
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
                    let typekind_ = typekind.unwrap_or_else(|| IntegerType::new(ctx, 64).into());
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
            let referenced_operation = search_value_in_block(&*p.name.value, block);
            match referenced_operation {
                Some(op) => op,
                None => panic!("Reference not found for {}", p.name.value),
            }
        }
        Code(code) => {
            let source = code.code.body.as_str().trim();
            let value = source.parse::<i64>().unwrap_or_else(|_| {
                panic!(
                    "code initializer '{{={}=}}' is not an integer literal and cannot be emitted as an MLIR constant",
                    source
                )
            });
            let result_type = typekind.unwrap_or_else(|| IntegerType::new(ctx, 64).into());
            block
                .append_operation(arith::constant(
                    ctx,
                    IntegerAttribute::new(result_type, value).into(),
                    location,
                ))
                .result(0)
                .unwrap()
                .into()
        }
        // Validation allows time values only for `time`, emitted as i64 nanoseconds.
        Time(_) => block
            .append_operation(arith::constant(
                ctx,
                IntegerAttribute::new(
                    IntegerType::new(ctx, 64).into(),
                    crate::ir::utility::expr_to_ns(&initializer.expr),
                )
                .into(),
                location,
            ))
            .result(0)
            .unwrap()
            .into(),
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

#[cfg(test)]
mod instance_tests {
    use super::*;

    #[test]
    fn nested_port_lookup_uses_expanded_names() {
        let source = "reactor R { output out:int } reactor Host { instance [2] x:R=R() }";
        let model = crate::ULFParser::parse_source(source, "instance-emission.ulf").unwrap();
        let expanded = crate::elaboration::elaborate(&model).unwrap();
        let instances: Vec<_> = expanded.reactors[1]
            .body
            .iter()
            .filter_map(|item| match item {
                ReactorBodyItem::Instantiation(i) => Some(i),
                _ => None,
            })
            .collect();
        assert_eq!(
            find_port_on_nested_instance("x_1", "out", true, &instances, &expanded),
            (0, "i32".into())
        );
    }
}
