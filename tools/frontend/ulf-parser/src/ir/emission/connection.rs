//! Connection and expanded channel emission.
use super::{
    emit_get_port_op, find_port_on_nested_instance, rflow, search_value_in_block,
    EmitMLIRConnection,
};
use crate::{
    ast::{Connection, Model, VarRef},
    elaboration,
    ir::utility,
};
use melior::{
    ir::{
        attribute::IntegerAttribute, operation::OperationBuilder, r#type::IntegerType, Block,
        Identifier, Location, Operation, Type, Value,
    },
    Context,
};

impl elaboration::Channel<'_, '_> {
    pub(super) fn emit_channel<'i>(&self, ctx: &'i Context, block: &Block<'i>) -> Operation<'i> {
        let integer = |value| IntegerAttribute::new(IntegerType::new(ctx, 64).into(), value);
        let index = |value| integer(i64::try_from(value).expect("validated index fits i64"));
        let mut op = rflow::connect(
            ctx,
            search_value_in_block(&self.from.instance, block)
                .expect("expanded source precedes connection"),
            search_value_in_block(&self.to.instance, block)
                .expect("expanded destination precedes connection"),
            index(self.from.port as u64).into(),
            index(self.to.port as u64).into(),
            Location::unknown(ctx),
        );
        op.set_unique_id(index(self.unique_id as u64));
        if let Some(after) = &self.source.after {
            op.set_after(integer(utility::expr_to_ns(&after.expression)));
        }
        // Each expanded member is an independent instance (bank index zero).
        // Preserve channel coordinates inside that member's multiport too.
        if self.member.is_none() || self.from.channel != 0 || self.to.channel != 0 {
            op.set_source_bank_index(integer(0));
            op.set_dest_bank_index(integer(0));
            op.set_source_port_index(index(self.from.channel));
            op.set_dest_port_index(index(self.to.channel));
        }
        op.into()
    }
}

impl<'a> EmitMLIRConnection for Connection<'a> {
    fn emit_connection<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        scope: &elaboration::Scope<'_, '_>,
        block: &Block<'i>,
        index_id: u32,
    ) -> Operation<'i> {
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
                let (port_index, payload_type) = find_port_on_nested_instance(
                    &*child_in.container.value,
                    &*child_in.variable.value,
                    false, // input port on the child
                    scope,
                    model,
                );
                let child_type = Type::parse(ctx, &format!("!rflow.input<{}>", payload_type))
                    .expect("valid child input type");
                let child_val = emit_get_port_op(
                    ctx,
                    block,
                    &*child_in.container.value,
                    &*child_in.variable.value,
                    port_index,
                    false,
                    child_type,
                );
                let parent_val = search_value_in_block(&*parent_in.name.value, block)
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
                let (port_index, payload_type) = find_port_on_nested_instance(
                    &*child_out.container.value,
                    &*child_out.variable.value,
                    true, // output port on the child
                    scope,
                    model,
                );
                let child_type = Type::parse(ctx, &format!("!rflow.output<{}>", payload_type))
                    .expect("valid child output type");
                let child_val = emit_get_port_op(
                    ctx,
                    block,
                    &*child_out.container.value,
                    &*child_out.variable.value,
                    port_index,
                    true,
                    child_type,
                );
                let parent_val = search_value_in_block(&*parent_out.name.value, block)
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
        fn extract_port<'v>(var_ref: &'v VarRef<'_>) -> (&'v str, &'v str) {
            let VarRef::Dotted(inst_dot_port) = var_ref else {
                panic!("unsupported connection endpoint: {:?}", var_ref);
            };
            (
                &inst_dot_port.container.value,
                &inst_dot_port.variable.value,
            )
        }

        let src_port = extract_port(lhs);
        let dest_port = extract_port(rhs);
        let resolve = |name: &str, port: &str, output| {
            let instance = scope.instance(name).expect("validated effective instance");
            // Effective instances are scalar by construction.
            let ports = instance.ports(model, output);
            let (index, port) = ports
                .iter()
                .enumerate()
                .find(|(_, p)| p.name.value == port)
                .expect("validated connection port");
            assert!(
                port.width.is_none(),
                "multiport connections must be elaborated"
            );
            index
        };
        let src_port_index = resolve(src_port.0, src_port.1, true);
        let dst_port_index = resolve(dest_port.0, dest_port.1, false);

        let mut connect_op_ = rflow::connect(
            ctx,
            search_value_in_block(src_port.0, block)
                .expect(format!("Instance {} not found", src_port.1).as_str()),
            search_value_in_block(dest_port.0, block)
                .expect(format!("Instance {} not found", dest_port.1).as_str()),
            IntegerAttribute::new(IntegerType::new(ctx, 64).into(), src_port_index as i64).into(),
            IntegerAttribute::new(IntegerType::new(ctx, 64).into(), dst_port_index as i64).into(),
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

        connect_op_.into()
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
