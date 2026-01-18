// test_invalid_connection.mlir

    lf.reactor @Test {
        lf.input @in : i32
        lf.connection @in -> @in  // error: cannot connect an input to itself
    }