//! Connection emission, including one operation per multiport channel.
use super::{
    emit_get_port_op, find_port_on_nested_instance, rflow, search_value_in_block,
    EmitMLIRConnection,
};
use crate::{
    ast::{Connection, Instantiation, Model, VarRef, WidthTerm},
    ir::utility,
};
use melior::{
    ir::{
        attribute::IntegerAttribute, operation::OperationBuilder, r#type::IntegerType, Block,
        Identifier, Location, Operation, Type, Value,
    },
    Context,
};

impl<'a> EmitMLIRConnection for Connection<'a> {
    fn emit_connection<'i>(
        &self,
        ctx: &'i Context,
        model: &Model<'i>,
        instances: &[&Instantiation<'_>],
        block: &Block<'i>,
        index_id: u32,
    ) -> Vec<Operation<'i>> {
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
                    instances,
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
                return vec![build_port_forward_op(
                    ctx,
                    parent_val,
                    child_val,
                    index_id,
                    Location::unknown(ctx),
                )];
            }
            (VarRef::Dotted(child_out), VarRef::Simple(parent_out)) => {
                // x.out -> out  (forward child output up to parent output)
                let (port_index, payload_type) = find_port_on_nested_instance(
                    &*child_out.container.value,
                    &*child_out.variable.value,
                    true, // output port on the child
                    instances,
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
                return vec![build_port_forward_op(
                    ctx,
                    child_val,
                    parent_val,
                    index_id,
                    Location::unknown(ctx),
                )];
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
        // Port index in the reactor definition, and the channel count of a
        // multiport (`None` for a scalar port).
        let resolve = |name: &str, port: &str, output| {
            let instance = instances
                .iter()
                .find(|i| i.instance.value == name)
                .expect("validated instance");
            assert!(instance.width.is_none(), "banks must be elaborated");
            let ports = model.instance_ports(instance, output);
            let (index, port) = ports
                .iter()
                .enumerate()
                .find(|(_, p)| p.name.value == port)
                .expect("validated connection port");
            let channels = port.width.map(|w| match w.terms.as_slice() {
                [WidthTerm::Integer(n)] => n.value,
                _ => unreachable!("validated fixed port width"),
            });
            (index, channels)
        };
        let (src_port_index, src_channels) = resolve(src_port.0, src_port.1, true);
        let (dst_port_index, dst_channels) = resolve(dest_port.0, dest_port.1, false);
        let integer = |value| IntegerAttribute::new(IntegerType::new(ctx, 64).into(), value);
        let index = |value: u64| integer(i64::try_from(value).expect("validated index fits i64"));

        let connect = |channel: Option<u64>| -> Operation<'i> {
            let mut op = rflow::connect(
                ctx,
                search_value_in_block(src_port.0, block)
                    .expect(format!("Instance {} not found", src_port.0).as_str()),
                search_value_in_block(dest_port.0, block)
                    .expect(format!("Instance {} not found", dest_port.0).as_str()),
                integer(src_port_index as i64).into(),
                integer(dst_port_index as i64).into(),
                Location::unknown(ctx),
            );
            op.set_unique_id(integer(index_id as i64));
            if let Some(after) = self.after.as_ref() {
                op.set_after(integer(utility::expr_to_ns(&after.expression)));
            }
            // Each instance is scalar after elaboration (bank index zero).
            if let Some(channel) = channel {
                op.set_source_bank_index(integer(0));
                op.set_dest_bank_index(integer(0));
                op.set_source_port_index(index(channel));
                op.set_dest_port_index(index(channel));
            }
            op.into()
        };
        // Validation guarantees equal widths on both sides.
        match src_channels.or(dst_channels) {
            Some(channels) => (0..channels).map(|c| connect(Some(c))).collect(),
            None => vec![connect(None)],
        }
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
