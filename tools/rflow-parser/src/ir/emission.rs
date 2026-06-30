use crate::ast::{
    Action, ActionOrigin, Deployment, Instantiation, Parameter, Reaction, Reactor, ReactorBodyItem,
    StateVar, Timer,
};
use crate::ir::{
    attr_parm_val_to_str, emit_action, emit_connect, emit_connection, emit_instance,
    emit_instantiation, emit_parameter, emit_reaction, emit_state_var, emit_timer,
    expression_to_str, initializer_to_str, type_ref_to_mlir,
};
use melior::ir::attribute::{ArrayAttribute, StringAttribute, TypeAttribute};
use melior::ir::operation::OperationBuilder;
use melior::ir::r#type::FunctionType;
use melior::ir::{
    Attribute, Block, BlockLike, Identifier, Location, Operation, Region, RegionLike, Type,
};
use melior::Context;

trait EmitMLIR {
    fn emit_mlir<'i>(&self, ctx: &'i Context) -> Operation<'i>;
}

impl EmitMLIR for Reactor {
    fn emit_mlir<'i>(&self, ctx: &'i Context) -> Operation<'i> {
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
        }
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
    }
}

impl EmitMLIR for StateVar {
    fn emit_mlir<'i>(&self, ctx: &'i Context) -> Operation<'i> {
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
