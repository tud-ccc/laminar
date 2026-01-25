// test_action.mlir

lf.reactor @Example {
        lf.input @in : i32
        lf.output @out : i32
        lf.action @a : i32 {kind = "logical"}
        lf.startup @startup_trigger
        lf.shutdown @shutdown_trigger
        
        lf.reaction triggers = [@startup_trigger] {
            lf.return
        }
        
        lf.reaction triggers = [@in] effects = [@a] {
            lf.return
        }
        
        lf.reaction triggers = [@a] effects = [@out] {
            lf.return
        }
        
        lf.reaction triggers = [@shutdown_trigger] {
            lf.return
        }
    }