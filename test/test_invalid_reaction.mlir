// test_invalid_reaction.mlir

    lf.reactor @Test {
        lf.reaction triggers = [] {  // error: reaction must have at least one trigger
        }
    }
