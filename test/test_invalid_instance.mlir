// test_invalid_instance.mlir

    lf.reactor @Main {
        lf.instance @s of @NonExistent  // error: reactor type does not exist
    }
