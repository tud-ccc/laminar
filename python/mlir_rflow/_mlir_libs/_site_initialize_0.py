def context_init_hook(context):
    from ._mlirDialectsRFlow import rflow as _rflow

    _rflow.register_dialect(context, load=True)
