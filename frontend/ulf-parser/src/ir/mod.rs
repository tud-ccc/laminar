mod custom_attribute;
mod emission;
mod utility;
pub(crate) use utility::type_ref_to_mlir;

use melior::{
    dialect::DialectRegistry,
    ir::{BlockLike, Location, Module},
    utility::register_all_dialects,
    Context,
};

use crate::ast::Model;
use crate::elaboration::Elaborate;

use crate::ir::emission::{EmitMLIRComponent, EmitMLIRStructure, Named};

pub fn get_context() -> Context {
    let registry = DialectRegistry::new();
    register_all_dialects(&registry);
    let context = Context::new();
    context.append_dialect_registry(&registry);
    context.load_all_available_dialects();
    context.set_allow_unregistered_dialects(true);
    context
}

/// Emit an elaborated model (`Elaborate::is_fully_elaborated`).
pub fn model_to_mlir<'i>(model: &Model<'i>, context: &'i Context) -> Module<'i> {
    assert!(
        model.is_fully_elaborated(),
        "emission requires an elaborated model"
    );
    let loc = Location::unknown(&context);
    let module = Module::new(loc);

    for (i, preamble) in model.preambles.iter().enumerate() {
        let sym_name = format!("preamble{}", i);
        let op = Named {
            node: preamble,
            sym_name: &sym_name,
        }
        .emit_component(&context, &module.body());
        module.body().append_operation(op);
    }

    for reactor in &model.reactors {
        let op = reactor.emit_structure(&context, model, &module.body());
        module.body().append_operation(op);
    }

    if let Some(dep) = &model.deployment {
        let op = dep.emit_structure(&context, model, &module.body());
        module.body().append_operation(op);
    }

    module
}
