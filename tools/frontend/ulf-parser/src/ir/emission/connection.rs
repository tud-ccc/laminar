//! Connection and expanded channel emission.
use super::{
    emit_get_port_op, find_port_on_nested_instance, rflow, search_value_in_block, ConnectionParent,
    EmitMLIRConnection,
};
use crate::{
    ast::{
        Connection, DeploymentBodyItem, Instantiation, Model, ReactorBodyItem, VarRef, WidthTerm,
    },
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

        // Expansion must happen before emission; this path is scalar-only.
        assert!(
            src_reactor.1 == 0
                && dest_reactor.1 == 0
                && src_port_index.1 == 0
                && dst_port_index.1 == 0,
            "bank and multiport connections must be elaborated before emission"
        );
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
