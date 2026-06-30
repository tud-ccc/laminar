mod emission;

use melior::{
    dialect::DialectRegistry,
    ir::{BlockLike, Location, Module},
    utility::register_all_dialects,
    Context,
};

use crate::ast::{Model, Reactor};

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

    let mut deployment: Option<&Reactor<'i>> = None;

    for reactor in &model.reactors {
        let is_deployment = reactor
            .modifiers
            .as_ref()
            .map(|m| m.span.trim() == "deployment")
            .unwrap_or(false);

        if is_deployment {
            deployment = Some(reactor);
        } else {
            let op = reactor.emit_mlir(&context, None);
            module.body().append_operation(op);
        }
    }

    if let Some(dep) = deployment {
        //let op = emit_deployment(&context, dep);
        //module.body().append_operation(op);
    }

    module
}
