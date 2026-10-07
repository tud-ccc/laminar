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

use crate::ir::emission::EmitMLIR;

pub fn get_context() -> Context {
    let registry = DialectRegistry::new();
    register_all_dialects(&registry);
    let context = Context::new();
    context.append_dialect_registry(&registry);
    context.load_all_available_dialects();
    context.set_allow_unregistered_dialects(true);
    context
}

pub fn model_to_mlir<'i>(model: &Model<'i>, context: &'i Context) -> Module<'i> {
    let loc = Location::unknown(&context);
    let module = Module::new(loc);

    for (i, preamble) in model.preambles.iter().enumerate() {
        let op = preamble.emit_mlir_i(&context, None, i as u32);
        module.body().append_operation(op);
    }

    for reactor in &model.reactors {
        let op = reactor.emit_mlir_with_model(&context, model, None);
        module.body().append_operation(op);
    }

    if let Some(dep) = &model.deployment {
        let op = dep.emit_mlir_with_model(&context, model, None);
        module.body().append_operation(op);
    }

    module
}
