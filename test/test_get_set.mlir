// test_get_set.mlir

lf.reactor @Processor {
        lf.input @in : i32
        lf.output @out : i32
        lf.action @a : i32 {kind = "logical"}
        lf.timer @t offset = 0 period = 1000000000
        
        lf.reaction triggers = [@in] effects = [@a] {
            %val = lf.get @in : i32
            lf.schedule @a(%val : i32) delay = 100000000
            lf.return
        }
        
        lf.reaction triggers = [@a] effects = [@out] {
            %val = lf.get @a : i32
            lf.set @out = %val : i32
            lf.return
        }
    }