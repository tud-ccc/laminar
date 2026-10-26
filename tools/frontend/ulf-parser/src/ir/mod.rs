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

use crate::elaboration::ElaboratedModel;

use crate::ir::emission::{EmitMLIRComponent, EmitMLIRStructure, ExpandedStructure, Named};

pub fn get_context() -> Context {
    let registry = DialectRegistry::new();
    register_all_dialects(&registry);
    let context = Context::new();
    context.append_dialect_registry(&registry);
    context.load_all_available_dialects();
    context.set_allow_unregistered_dialects(true);
    context
}

pub fn model_to_mlir<'i>(expanded: &ElaboratedModel<'_, 'i>, context: &'i Context) -> Module<'i> {
    let model = expanded.source;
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

    assert_eq!(
        model.reactors.len(),
        expanded.reactors.len(),
        "validated reactor plans"
    );
    for (reactor, scope) in model.reactors.iter().zip(&expanded.reactors) {
        let op = ExpandedStructure {
            node: reactor,
            scope,
        }
        .emit_structure(&context, model, &module.body());
        module.body().append_operation(op);
    }

    if let Some(dep) = &model.deployment {
        let scope = expanded
            .deployment
            .as_ref()
            .expect("validated deployment plan");
        let op =
            ExpandedStructure { node: dep, scope }.emit_structure(&context, model, &module.body());
        module.body().append_operation(op);
    }

    module
}
