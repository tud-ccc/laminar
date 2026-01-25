// test_full.mlir

lf.reactor @Sender {
        lf.output @out : i32
        lf.parameter @interval : i64 = 1000000000
        lf.timer @t offset = 0 period = 1000000000
        lf.state @count : i32 = 0 : i32
        
        lf.reaction triggers = [@t] effects = [@out] {
            %time = lf.get_time "logical" : i64
            %c = arith.constant 42 : i32
            lf.set @out = %c : i32
            lf.return
        }
    }
    
    lf.reactor @Receiver {
        lf.input @in : i32
        lf.startup @start
        lf.shutdown @stop
        
        lf.reaction triggers = [@start] {
            lf.return
        }
        
        lf.reaction triggers = [@in] {
            %val = lf.get @in : i32
            lf.return
        }
        
        lf.reaction triggers = [@stop] {
            lf.return
        }
    }
    
    lf.reactor @Main {
        lf.instance @s of @Sender
        lf.instance @r of @Receiver
        lf.connection @s::@out -> @r::@in
        lf.delay @s::@out -> @r::@in after = 500000000
    }