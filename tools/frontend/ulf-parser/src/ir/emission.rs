use crate::elaboration::{self, BodyItem, OriginalBodyItem};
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

/// Connections, which also need the enclosing reactor or deployment to find
/// instance declarations. unique_id identifies the connection in codegen.
pub trait EmitMLIRConnection {
    fn emit_connection<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        parent: ConnectionParent<'_, 'i>,
        block: &Block<'i>,
        unique_id: u32,
    ) -> Operation<'i>;
}

pub enum ConnectionParent<'a, 'i> {
    Reactor(&'a Reactor<'i>),
    Deployment(&'a Deployment<'i>),
}

/// A reaction or preamble with the symbol name chosen by its parent.
pub struct Named<'a, T> {
    pub node: &'a T,
    pub sym_name: &'a str,
}

pub struct ExpandedStructure<'plan, 'a, 'src, T> {
    pub node: &'a T,
    pub scope: &'plan elaboration::Scope<'a, 'src>,
}

impl EmitMLIRStructure for ExpandedStructure<'_, '_, '_, Reactor<'_>> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: &Block<'i>,
    ) -> Operation<'i> {
        let reactor = self.node;
        let loc = Location::unknown(ctx);
        let name = reactor.name.as_ref().map(|id| id.value).unwrap_or("");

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

        // Reserve later explicit declarations too. Generated names remain
        // distinct because the counter only advances within this reactor.
        let explicit_reaction_names: std::collections::BTreeSet<_> = reactor
            .body
            .iter()
            .filter_map(|item| match item {
                ReactorBodyItem::Reaction(reaction) => {
                    reaction.name.as_ref().map(|name| name.value)
                }
                _ => None,
            })
            .collect();
        let mut counter_reaction: u32 = 0;
        for item in self.scope.body() {
            let item = match item {
                BodyItem::Original(OriginalBodyItem::Reactor(item)) => item,
                BodyItem::Instance(instance) => {
                    block.append_operation(instance.emit_structure(ctx, model, &block));
                    continue;
                }
                BodyItem::Connection { source, unique_id } => {
                    block.append_operation(source.emit_connection(
                        ctx,
                        model,
                        ConnectionParent::Reactor(reactor),
                        &block,
                        u32::try_from(unique_id).expect("connection ID fits u32"),
                    ));
                    continue;
                }
                BodyItem::Channel(channel) => {
                    block.append_operation(channel.emit_channel(ctx, model, self.scope, &block));
                    continue;
                }
                BodyItem::Original(OriginalBodyItem::Deployment(_)) => {
                    unreachable!("reactor scope contains reactor items")
                }
            };
            match item {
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
                    .emit_with_context(ctx, model, reactor, &block);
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

impl<'a> EmitMLIRComponent for Action<'a> {
    fn emit_component<'i>(&self, ctx: &'i Context, _block: &Block<'i>) -> Operation<'i> {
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
        let loc = Location::name(ctx, self.name.value, Location::unknown(ctx));
        let timer_type = Type::parse(ctx, "!rflow.timer").expect("valid !rflow.timer type");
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

        rflow::timer(ctx, timer_type, offset_val.into(), period_val.into(), loc).into()
    }
}

impl EmitMLIRStructure for elaboration::Instance<'_, '_> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        block: &Block<'i>,
    ) -> Operation<'i> {
        let source = self.source;
        let loc = Location::name(ctx, &self.name, Location::unknown(ctx));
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
                    Location::name(ctx, parameter.name.value, Location::unknown(ctx));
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
            FlatSymbolRefAttribute::new(ctx, source.reactor.value),
            loc,
        );

        instance.into()
    }
}

impl elaboration::Channel<'_, '_> {
    fn emit_channel<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        scope: &elaboration::Scope<'_, '_>,
        block: &Block<'i>,
    ) -> Operation<'i> {
        let port_index = |instance_name: &str, port_name: &str, output: bool| {
            let instance = scope
                .instances
                .iter()
                .find(|i| i.name == instance_name)
                .expect("validated expanded instance");
            let reactor = model
                .reactors
                .iter()
                .find(|r| {
                    r.name
                        .as_ref()
                        .is_some_and(|name| name.value == instance.source.reactor.value)
                })
                .expect("validated reactor definition");
            reactor
                .body
                .iter()
                .filter_map(|item| match item {
                    ReactorBodyItem::OutputPort(p) if output => Some(p.name.value),
                    ReactorBodyItem::InputPort(p) if !output => Some(p.name.value),
                    _ => None,
                })
                .position(|name| name == port_name)
                .expect("validated scalar port")
        };
        let integer = |value| IntegerAttribute::new(IntegerType::new(ctx, 64).into(), value);
        let mut op = rflow::connect(
            ctx,
            search_value_in_block(&self.source_instance, block)
                .expect("expanded source precedes connection"),
            search_value_in_block(&self.destination_instance, block)
                .expect("expanded destination precedes connection"),
            integer(port_index(&self.source_instance, self.source_port.value, true) as i64).into(),
            integer(port_index(
                &self.destination_instance,
                self.destination_port.value,
                false,
            ) as i64)
            .into(),
            Location::unknown(ctx),
        );
        op.set_unique_id(integer(
            i64::try_from(self.unique_id).expect("connection ID fits i64"),
        ));
        if let Some(after) = &self.source.after {
            op.set_after(integer(utility::expr_to_ns(&after.expression)));
        }
        // Every member is a scalar instance. Bank/channel indices use the
        // dialect's zero defaults, rather than the old bank member index.
        op.into()
    }
}

impl<'a> EmitMLIRConnection for Connection<'a> {
    fn emit_connection<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        parent: ConnectionParent<'_, 'i>,
        block: &Block<'i>,
        index_id: u32,
    ) -> Operation<'i> {
        let (reactor, deployment) = match parent {
            ConnectionParent::Reactor(reactor) => (Some(reactor), None),
            ConnectionParent::Deployment(deployment) => (None, Some(deployment)),
        };
        if self.lhs.ports.len() > 1 || self.rhs.len() > 1 {
            todo!("multi-port connections are not yet handled");
        }

        let lhs = &self.lhs.ports[0];
        let rhs = &self.rhs[0];

        // Port-forwarding: one side is a Simple ref (enclosing reactor port) and
        // the other is a Dotted ref (child instance port).
        match (lhs, rhs) {
            (VarRef::Simple(parent_in), VarRef::Dotted(child_in)) => {
                // in -> x.in  (forward parent input down to child input)
                let r = reactor.expect("port forwarding requires a reactor context");
                let (port_index, payload_type) = find_port_on_nested_instance(
                    child_in.container.value,
                    child_in.variable.value,
                    false, // input port on the child
                    r,
                    model,
                );
                let child_type = Type::parse(ctx, &format!("!rflow.input<{}>", payload_type))
                    .expect("valid child input type");
                let child_val = emit_get_port_op(
                    ctx,
                    block,
                    child_in.container.value,
                    child_in.variable.value,
                    port_index,
                    false,
                    child_type,
                );
                let parent_val = search_value_in_block(parent_in.name.value, block)
                    .unwrap_or_else(|| panic!("parent port '{}' not found", parent_in.name.value));
                return build_port_forward_op(
                    ctx,
                    parent_val,
                    child_val,
                    index_id,
                    Location::unknown(ctx),
                );
            }
            (VarRef::Dotted(child_out), VarRef::Simple(parent_out)) => {
                // x.out -> out  (forward child output up to parent output)
                let r = reactor.expect("port forwarding requires a reactor context");
                let (port_index, payload_type) = find_port_on_nested_instance(
                    child_out.container.value,
                    child_out.variable.value,
                    true, // output port on the child
                    r,
                    model,
                );
                let child_type = Type::parse(ctx, &format!("!rflow.output<{}>", payload_type))
                    .expect("valid child output type");
                let child_val = emit_get_port_op(
                    ctx,
                    block,
                    child_out.container.value,
                    child_out.variable.value,
                    port_index,
                    true,
                    child_type,
                );
                let parent_val = search_value_in_block(parent_out.name.value, block)
                    .unwrap_or_else(|| panic!("parent port '{}' not found", parent_out.name.value));
                return build_port_forward_op(
                    ctx,
                    child_val,
                    parent_val,
                    index_id,
                    Location::unknown(ctx),
                );
            }
            _ => {}
        }

        // Instance-to-instance connection (both sides are Dotted refs).
        let extract_port = |var_ref: &VarRef<'a>| -> (&str, &str) {
            let VarRef::Dotted(inst_dot_port) = var_ref else {
                panic!("unsupported connection endpoint: {:?}", var_ref);
            };
            (inst_dot_port.container.value, inst_dot_port.variable.value)
        };

        let src_port = extract_port(lhs);
        let dest_port = extract_port(rhs);
        let src_reactor_instance: Option<(&'i str, u64)> = None;
        let dest_reactor_instance: Option<(&'i str, u64)> = None;
        let mut src_reactor_type: Option<(&str, u64)> = None;
        let mut dest_reactor_type: Option<(&str, u64)> = None;

        let find_reactor_type_fn = |i: &Instantiation<'i>,
                                    reactor: &Option<(&'i str, u64)>,
                                    port: (&str, &str)|
         -> Option<(&str, u64)> {
            let bank_width: u64 = i
                .width
                .as_ref()
                .and_then(|w| w.terms.first())
                .and_then(|term| match term {
                    WidthTerm::Integer(ival) => Some(ival.value),
                    _ => None,
                })
                .unwrap_or(0);
            if i.instance.value == port.0 {
                Some((i.reactor.value, bank_width))
            } else {
                None
            }
        };

        if let Some(r) = reactor {
            for item in &r.body {
                if src_reactor_instance.is_some() && dest_reactor_instance.is_some() {
                    break;
                }
                if let ReactorBodyItem::Instantiation(i) = item {
                    if i.instance.value == src_port.0 {
                        src_reactor_type =
                            find_reactor_type_fn(&i, &src_reactor_instance, src_port);
                    }

                    if i.instance.value == dest_port.0 {
                        dest_reactor_type =
                            find_reactor_type_fn(&i, &dest_reactor_instance, dest_port);
                    }
                }
            }
        }
        if let Some(d) = deployment {
            for item in &d.body {
                if src_reactor_instance.is_some() && dest_reactor_instance.is_some() {
                    break;
                }
                if let DeploymentBodyItem::Instantiation(i) = item {
                    if i.instance.value == src_port.0 {
                        src_reactor_type =
                            find_reactor_type_fn(&i, &src_reactor_instance, src_port);
                    }

                    if i.instance.value == dest_port.0 {
                        dest_reactor_type =
                            find_reactor_type_fn(&i, &dest_reactor_instance, dest_port);
                    }
                }
            }
        }

        let src_reactor = src_reactor_type.expect("Connection Source Reactor not found");
        let dest_reactor = dest_reactor_type.expect("Connection Destination Reactor not found");
        let mut src_port_index: Option<(usize, u64)> = None;
        let mut dst_port_index: Option<(usize, u64)> = None;

        let width_index_fn = |width: &Option<crate::ast::WidthSpec<'i>>| -> u64 {
            let mut portindex: u64 = 0;
            if let Some(width) = width {
                if width.terms.len() > 0 {
                    if let WidthTerm::Integer(i) = &width.terms[0] {
                        portindex = i.value;
                    }
                }
            }
            portindex
        };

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
                    .map(|(pos, op)| (pos, width_index_fn(&op.width)));
            }
            if nm.value == dest_reactor.0 {
                dst_port_index = reactor_i
                    .body
                    .iter()
                    .filter_map(|b| match b {
                        ReactorBodyItem::InputPort(ip) => Some(ip),
                        _ => None,
                    })
                    .enumerate()
                    .find(|(_, op)| op.name.value == dest_port.1)
                    .map(|(pos, op)| (pos, width_index_fn(&op.width)));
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
        connect_op_.set_unique_id(IntegerAttribute::new(
            IntegerType::new(ctx, 64).into(),
            index_id as i64,
        ));
        if let Some(after) = self.after.as_ref() {
            connect_op_.set_after(IntegerAttribute::new(
                IntegerType::new(ctx, 64).into(),
                utility::expr_to_ns(&after.expression),
            ));
        }

        if src_reactor.1 != 0 && src_port_index.1 == 0 {
            emit_bank_or_port_connections(
                ctx,
                &block,
                &mut connect_op_,
                index_id,
                src_reactor.1,
                true,
                dest_reactor.1,
                dst_port_index.1,
            );
        } else if src_reactor.1 == 0 && src_port_index.1 != 0 {
            emit_bank_or_port_connections(
                ctx,
                &block,
                &mut connect_op_,
                index_id,
                src_port_index.1,
                false,
                dest_reactor.1,
                dst_port_index.1,
            );
        }
        connect_op_.into()
    }
}
impl EmitMLIRStructure for ExpandedStructure<'_, '_, '_, Deployment<'_>> {
    fn emit_structure<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        _: &Block<'i>,
    ) -> Operation<'i> {
        let loc = Location::unknown(ctx);
        let name = self
            .node
            .name
            .as_ref()
            .map(|id| id.value)
            .unwrap_or("deployment");

        let region = Region::new();
        let block = Block::new(&[]);

        for item in self.scope.body() {
            match item {
                BodyItem::Instance(instantiation) => {
                    let op = instantiation.emit_structure(ctx, model, &block);
                    block.append_operation(op);
                }
                BodyItem::Connection {
                    source: conn,
                    unique_id,
                } => {
                    let op = conn.emit_connection(
                        ctx,
                        model,
                        ConnectionParent::Deployment(self.node),
                        &block,
                        u32::try_from(unique_id).expect("connection ID fits u32"),
                    );
                    block.append_operation(op);
                }
                BodyItem::Channel(channel) => {
                    block.append_operation(channel.emit_channel(ctx, model, self.scope, &block));
                }
                BodyItem::Original(_) => {
                    unreachable!("deployment contains only instances and connections")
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
        reactor: &Reactor<'i>,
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
                        resolve_varref_to_value(varref, ctx, block, model, reactor, false);
                    sources.push(StringAttribute::new(ctx, &name).into());
                    sourcetypes.push(val);
                }
            }
        }

        if let Some(obs) = reaction.observers.as_ref() {
            for varref in &obs.value {
                let (name, val) =
                    resolve_varref_to_value(varref, ctx, block, model, reactor, false);
                observers.push(StringAttribute::new(ctx, &name).into());
                observertypes.push(val);
            }
        }
        if let Some(eff) = reaction.effects.as_ref() {
            for varref in &eff.value {
                let (name, val) = resolve_varref_to_value(varref, ctx, block, model, reactor, true);
                effects.push(StringAttribute::new(ctx, &name).into());
                effecttypes.push(val);
            }
        }
        let location_r: Location<'_> = if let Some(name) = &reaction.name {
            Location::name(&ctx, name.value, loc)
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
fn emit_bank_or_port_connections<'i>(
    ctx: &'i Context,
    block: &Block<'i>,
    connect_op_: &mut rflow::ConnectOperation<'i>,
    index_id: u32,
    src_width: u64,
    src_is_bank: bool,
    dest_reactor_width: u64,
    dest_port_width: u64,
) {
    let mk = |v: i64| IntegerAttribute::new(IntegerType::new(ctx, 64).into(), v);
    let src_indices = |i: u64| if src_is_bank { (i, 0) } else { (0, i) };

    let mut src_curr_i: u64 = 0;
    for i in 0..(src_width - 1) {
        let (dest_bank, dest_port) = if dest_reactor_width == 0 && i < dest_port_width - 1 {
            (0, i)
        } else if dest_port_width == 0 && i < dest_reactor_width - 1 {
            (i, 0)
        } else {
            todo!("Case of Multiports and multibanks need to be handled");
        };

        let (src_bank, src_port) = src_indices(i);
        let mut connect_op_c = connect_op_.clone();
        connect_op_c.set_source_bank_index(mk(src_bank as i64));
        connect_op_c.set_source_port_index(mk(src_port as i64));
        connect_op_c.set_dest_bank_index(mk(dest_bank as i64));
        connect_op_c.set_dest_port_index(mk(dest_port as i64));
        connect_op_c.set_unique_id(mk(index_id as i64));
        block.append_operation(connect_op_c.into());

        src_curr_i = i + 1;
    }

    let (src_bank, src_port) = src_indices(src_curr_i);
    if dest_reactor_width == 0 && src_curr_i < dest_port_width {
        connect_op_.set_source_bank_index(mk(src_bank as i64));
        connect_op_.set_source_port_index(mk(src_port as i64));
        connect_op_.set_dest_bank_index(mk(0));
        connect_op_.set_dest_port_index(mk(src_curr_i as i64));
    } else if dest_port_width == 0 && src_curr_i < dest_reactor_width {
        connect_op_.set_source_bank_index(mk(src_bank as i64));
        connect_op_.set_source_port_index(mk(src_port as i64));
        connect_op_.set_dest_bank_index(mk(src_curr_i as i64));
        connect_op_.set_dest_port_index(mk(0));
    }
}
/// Finds the port index and MLIR payload type string for a named port on a
/// nested reactor instance. `is_output` selects output vs input ports.
fn find_port_on_nested_instance(
    instance_name: &str,
    port_name: &str,
    is_output: bool,
    reactor: &crate::ast::Reactor<'_>,
    model: &crate::ast::Model<'_>,
) -> (usize, String) {
    let reactor_type_name = reactor
        .body
        .iter()
        .find_map(|b| match b {
            ReactorBodyItem::Instantiation(inst) if inst.instance.value == instance_name => {
                Some(inst.reactor.value)
            }
            _ => None,
        })
        .unwrap_or_else(|| panic!("instance '{}' not found in reactor body", instance_name));

    let nested = model
        .reactors
        .iter()
        .find(|r| {
            r.name
                .as_ref()
                .is_some_and(|n| n.value == reactor_type_name)
        })
        .unwrap_or_else(|| panic!("reactor type '{}' not found in model", reactor_type_name));

    nested
        .body
        .iter()
        .filter_map(|b| match b {
            ReactorBodyItem::OutputPort(p) if is_output => Some((
                p.name.value,
                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref()),
            )),
            ReactorBodyItem::InputPort(p) if !is_output => Some((
                p.name.value,
                crate::ir::utility::type_ref_to_mlir(p.type_ref.as_ref()),
            )),
            _ => None,
        })
        .enumerate()
        .find(|(_, (name, _))| *name == port_name)
        .map(|(idx, (_, ty))| (idx, ty))
        .unwrap_or_else(|| {
            let kind = if is_output { "output" } else { "input" };
            panic!(
                "{} port '{}' not found on reactor '{}'",
                kind, port_name, reactor_type_name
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
    reactor: &crate::ast::Reactor<'_>,
    is_effect: bool,
) -> (String, Value<'i, 'b>) {
    match varref {
        VarRef::Simple(s) => {
            let val = search_value_in_block(s.name.value, block)
                .unwrap_or_else(|| panic!("reference not found for '{}'", s.name.value));
            (s.name.value.to_string(), val)
        }
        VarRef::Dotted(dt) => {
            let is_output = !is_effect;
            let (port_index, payload_type) = find_port_on_nested_instance(
                dt.container.value,
                dt.variable.value,
                is_output,
                reactor,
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
                dt.container.value,
                dt.variable.value,
                port_index,
                is_output,
                result_type,
            );
            (format!("{}.{}", dt.container.value, dt.variable.value), val)
        }
        VarRef::Interleaved(_) => panic!("interleaved VarRef not yet supported in reactions"),
    }
}

/// Builds and returns a `rflow.port_forward` operation. The caller is
/// responsible for appending it to the block.
fn build_port_forward_op<'i>(
    ctx: &'i Context,
    source: Value<'i, '_>,
    dest: Value<'i, '_>,
    unique_id: u32,
    loc: Location<'i>,
) -> Operation<'i> {
    OperationBuilder::new("rflow.port_forward", loc)
        .add_operands(&[source, dest])
        .add_attributes(&[(
            Identifier::new(ctx, "unique_id"),
            IntegerAttribute::new(IntegerType::new(ctx, 64).into(), unique_id as i64).into(),
        )])
        .build()
        .expect("valid rflow.port_forward")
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
            let referenced_operation = search_value_in_block(p.name.value, block);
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
        Time(_) => panic!("Time values are currently unhandled for variables"),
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
